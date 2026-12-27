#include "Tools/testsettings.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "evaluationstate.h"
#include "livestate.h"
#include "page.h"
#include "screenshot.h"
#include "statictrainer.h"
#include "viewchecks.h"

#include <QColor>
#include <QJSValue>
#include <QSignalSpy>
#include <QtMath>

// The views Plakat and Kern, each in its frame
class MobeatzPosterCoreTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPosterCore")};
    LiveState live;
    MobeatzPosterCoreTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
    }

    QVariantMap properties(bool reducedMotion = false) {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)}, {QStringLiteral("reducedMotion"), reducedMotion}};
    }
    void startWith(const char *view) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
        settings.qsettings.sync();
    }
    void train(double power, double heart, double cadence, double resistance, int seconds = 2055) {
        StaticTrainer trainer(power, heart, cadence, resistance);
        trainer.setProperty(LiveState::simulatedProperty, true);
        trainer.setSeconds(seconds);
        live.update(&trainer);
    }
    /** A pulse in the middle of zone 1 to 5. */
    int pulseIn(int zone) const {
        return (live.zoneLimits().at(zone - 1).toInt() + live.zoneLimits().at(zone).toInt()) / 2;
    }
    static double luminance(const QColor &color) {
        const auto part = [](double v) { return v <= 0.03928 ? v / 12.92 : qPow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * part(color.redF()) + 0.7152 * part(color.greenF()) + 0.0722 * part(color.blueF());
    }
    static double contrast(const QColor &a, const QColor &b) {
        const double x = luminance(a) + 0.05, y = luminance(b) + 0.05;
        return qMax(x, y) / qMin(x, y);
    }
    static QColor color(QQuickItem *item, const char *property) { return item->property(property).value<QColor>(); }
};

TEST_F(MobeatzPosterCoreTest, ShowTheValuesOfTheLiveState) {
    train(223, 150, 80, 14);
    for (const char *id : {"poster", "core"}) {
        startWith(id);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(), size);
            EXPECT_EQ(QStringLiteral("150"), page.text("pulse")) << id;
            EXPECT_EQ(live.zoneName(), page.text("zoneName")) << id;
            EXPECT_EQ(QStringLiteral("34:15"), page.text("fieldTime")) << id; // there is no target yet
            EXPECT_EQ(QStringLiteral("223"), page.text("field0")) << id;
            EXPECT_EQ(QStringLiteral("80"), page.text("field1")) << id;
            EXPECT_EQ(QStringLiteral("14"), page.text("field2")) << id;
            EXPECT_EQ(QStringLiteral("efficiency"), page["field3"]->property("metricId").toString()) << id;
        }
    }
}

TEST_F(MobeatzPosterCoreTest, ShowMissingValuesAsMissing) {
    train(qQNaN(), qQNaN(), qQNaN(), 7);
    for (const char *id : {"poster", "core"}) {
        startWith(id);
        Page page("LiveFrame.qml", properties(), portrait);
        EXPECT_EQ(QStringLiteral("–"), page.text("pulse")) << id;
        EXPECT_EQ(QStringLiteral("kein Puls"), page.text("zoneName")) << id;
        EXPECT_EQ(QStringLiteral("–"), page.text("field0")) << id;
        EXPECT_EQ(QStringLiteral("7"), page.text("field2")) << id;
    }
}

// The number is an outline in a picture of its own, nothing of it may be cut off
TEST_F(MobeatzPosterCoreTest, ThePosterShowsTheWholePulse) {
    startWith("poster");
    for (const int pulse : {68, 101, 156, 200}) {
        train(150, pulse, 70, 12);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(true), size);
            QTest::qWait(200);
            QQuickItem *item = page["pulse"];
            const QImage image = page.window.grabWindow();
            const double ratio = double(image.width()) / size.width();
            const QRectF box = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            const QRect area = QRectF(box.topLeft() * ratio, box.size() * ratio).toAlignedRect() & image.rect();
            int top = area.height(), bottom = -1;
            for (int y = 0; y < area.height(); y++) {
                for (int x = 0; x < area.width(); x++) {
                    if (qGray(image.pixel(area.x() + x, area.y() + y)) < 40) {
                        top = qMin(top, y);
                        bottom = y;
                        break;
                    }
                }
            }
            const double above = double(top) / area.height(), below = 1 - double(bottom + 1) / area.height();
            EXPECT_GT(above, 0.002) << pulse << " " << size.width();
            EXPECT_LT(above, 0.08) << pulse << " " << size.width();
            EXPECT_GT(below, 0.002) << pulse << " " << size.width();
            EXPECT_NEAR(above, below, 0.01) << pulse << " " << size.width();
        }
    }
}

TEST_F(MobeatzPosterCoreTest, KeepTheirPartsApart) {
    const QStringList names{QStringLiteral("pulse"),  QStringLiteral("zoneName"), QStringLiteral("fieldTime"),
                            QStringLiteral("field0"), QStringLiteral("field1"),   QStringLiteral("field2"),
                            QStringLiteral("field3"), QStringLiteral("pauseButton"), QStringLiteral("moreButton"),
                            QStringLiteral("badge")};
    for (const char *id : {"poster", "core"}) {
        startWith(id);
        for (const QVector<double> &v : {QVector<double>{5, 45, 5, 5}, {150, 141, 70, 12}, {999, 230, 188, 100}}) {
            train(v.at(0), v.at(1), v.at(2), v.at(3), 35999); // 9:59:59
            for (const QSize &size : {landscape, portrait}) {
                for (const bool bars : {false, true}) { // camera and system bars
                    EvaluationState evaluation;
                    QVariantMap all = properties(true);
                    all.insert(QStringLiteral("evaluation"), QVariant::fromValue(&evaluation));
                    const int left = bars && size == landscape ? 60 : 0, top = bars && size == portrait ? 60 : 0;
                    const int bottom = bars ? 24 : 0;
                    all.insert(QStringLiteral("insetLeft"), left);
                    all.insert(QStringLiteral("insetTop"), top);
                    all.insert(QStringLiteral("insetBottom"), bottom);
                    Page page("LiveFrame.qml", all, size);
                    for (const char *name : {"fieldTime", "field0", "field1", "field2", "field3"})
                        page[name]->setProperty("standardLabel", true); // as with another metric
                    page["badge"]->setWidth(page["badge"]->property("widest").toReal()); // the longest text
                    QTest::qWait(50);
                    const QRectF free = QRectF(QPointF(0, 0), size).adjusted(left, top, 0, -bottom);
                    QVector<QRectF> boxes;
                    for (const QString &name : names) {
                        QQuickItem *item = findItem(page.item.data(), name);
                        ASSERT_TRUE(item) << id << " " << qPrintable(name);
                        const QRectF box = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
                        EXPECT_TRUE(free.contains(box)) << id << " " << qPrintable(name) << " of " << size.width();
                        for (int i = 0; i < boxes.size(); i++)
                            EXPECT_FALSE(boxes.at(i).intersects(box))
                                << id << " " << qPrintable(name) << " over " << qPrintable(names.at(i)) << ", power "
                                << v.at(0) << ", width " << size.width() << ", bars " << bars;
                        boxes.append(box);
                        const QVariant shown = item->property("contentWidth");
                        if (shown.isValid())
                            EXPECT_LE(shown.toReal(), item->width() + 0.5) << id << " " << qPrintable(name);
                    }
                }
            }
        }
    }
}

// Every metric in every field, with the longest value it can reach
TEST_F(MobeatzPosterCoreTest, EveryMetricFitsIntoEveryField) {
    train(223, 150, 80, 14);
    const auto shownSize = [](QQuickItem *text) {
        return text->property("fontInfo").value<QJSValue>().property(QStringLiteral("pixelSize")).toInt();
    };
    for (const char *id : {"poster", "core"}) {
        startWith(id);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(true), size);
            for (const char *name : {"fieldTime", "field0", "field1", "field2", "field3"}) {
                QQuickItem *field = page[name];
                ASSERT_TRUE(field) << id << " " << name;
                QQuickItem *number = findItem(field, QStringLiteral("number"));
                QQuickItem *label = findItem(field, QStringLiteral("label"));
                for (QObject *metric : live.metrics()) {
                    const QString metricId = metric->property("id").toString();
                    field->setProperty("standard", metricId);
                    field->setProperty("standardLabel", true);
                    for (const char *text : {"1:23:45", "12345,67"}) {
                        number->setProperty("text", QString::fromLatin1(text));
                        QTest::qWait(1);
                        EXPECT_LE(number->property("contentWidth").toReal(), field->width()) << id << " " << name;
                        EXPECT_GE(shownSize(number), 18) << id << " " << name;
                    }
                    EXPECT_FALSE(label->property("truncated").toBool()) << id << " " << name << " " << qPrintable(metricId);
                    EXPECT_GE(shownSize(label), 13) << id << " " << name << " " << qPrintable(metricId);
                }
            }
        }
    }
}

// WCAG: 4.5 for texts, at every pulse, so also in the soft change between two zones
TEST_F(MobeatzPosterCoreTest, TextsHaveEnoughContrastInEveryZone) {
    for (const char *id : {"poster", "core"}) {
        startWith(id);
        const bool poster = id == QByteArray("poster");
        train(223, 150, 80, 14);
        Page page("LiveFrame.qml", properties(true), landscape);
        QQuickItem *view = page[poster ? "posterView" : "coreView"];
        ASSERT_TRUE(view) << id;
        double lowest[6] = {99, 99, 99, 99, 99, 99};
        for (int pulse = 0; pulse <= 200; pulse += pulse ? 1 : 80) {
            train(223, pulse ? pulse : qQNaN(), 80, 14);
            QColor ground = color(view, poster ? "paper" : "ground");
            if (poster) { // the darker part shows how much of a section is over
                const QColor over = color(page["sectionProgress"], "color");
                const double rest = 1 - over.alphaF();
                ground = QColor::fromRgbF(ground.redF() * rest + over.redF() * over.alphaF(),
                                          ground.greenF() * rest + over.greenF() * over.alphaF(),
                                          ground.blueF() * rest + over.blueF() * over.alphaF());
            }
            QVector<QColor> inks{color(page["pulse"], "color"), color(page["zoneName"], "color")};
            for (const char *name : {"fieldTime", "field0", "field3"})
                inks << color(page[name], "ink") << color(page[name], "labelInk");
            for (const QColor &ink : inks) {
                ASSERT_TRUE(ink.isValid() && ground.isValid());
                EXPECT_GE(contrast(ink, ground), 4.5) << id << ", pulse " << pulse;
                lowest[live.zone()] = qMin(lowest[live.zone()], contrast(ink, ground));
            }
        }
        std::cout << "Contrast " << id << ", without a pulse and zone 1 to 5:";
        for (double value : lowest)
            std::cout << " " << value;
        std::cout << std::endl;
    }
}

TEST_F(MobeatzPosterCoreTest, BeatAndTurnUnlessMotionIsReduced) {
    train(223, 150, 80, 14);
    for (const char *id : {"poster", "core"}) {
        startWith(id);
        for (const bool reduced : {false, true}) {
            Page page("LiveFrame.qml", properties(reduced), landscape);
            QQuickItem *core = page["coreView"];
            const auto turned = [core] { return core && core->property("spin").toDouble() > 0.5; };
            if (reduced) {
                for (int i = 0; i < 60; i++) {
                    QTest::qWait(15);
                    EXPECT_LE(page["heartBeat"]->property("beat").toDouble(), 0.4) << id;
                }
                EXPECT_FALSE(turned());
            } else { // a busy computer needs longer
                EXPECT_TRUE(beats(page)) << id;
                EXPECT_TRUE(!core || QTest::qWaitFor(turned, 10000));
            }
        }
    }
}

TEST_F(MobeatzPosterCoreTest, TheCoreGrowsWithThePowerAndTurnsWithTheLegs) {
    startWith("core");
    train(60, qQNaN(), 0, 5);
    Page page("LiveFrame.qml", properties(), landscape);
    QTest::qWait(300);
    QQuickItem *core = page["coreView"];
    const double calm = core->property("amplitude").toDouble();
    EXPECT_EQ(0, core->property("spin").toDouble());
    train(250, qQNaN(), 80, 5);
    EXPECT_TRUE(QTest::qWaitFor([&] { return core->property("amplitude").toDouble() > calm + 0.2; }, 3000));
    EXPECT_GT(core->property("spin").toDouble(), 0);

    // With reduced motion the form still shows the power
    train(60, qQNaN(), 80, 5);
    Page still("LiveFrame.qml", properties(true), landscape);
    train(250, qQNaN(), 80, 5);
    EXPECT_GT(still["coreView"]->property("amplitude").toDouble(), calm + 0.2);
}

// Two hours on battery: pictures only while something moves, and no more of them than the eye needs
TEST_F(MobeatzPosterCoreTest, DrawSparingly) {
    const auto frames = [](Page &page) {
        QTest::qWait(700);
        QSignalSpy swapped(&page.window, &QQuickWindow::frameSwapped);
        QTest::qWait(3000);
        return swapped.count() / 3.0;
    };
    train(223, 120, 80, 14);
    double moving[2], still[2];
    for (int i = 0; i < 2; i++) {
        startWith(i ? "core" : "poster");
        Page page("LiveFrame.qml", properties(), landscape);
        moving[i] = frames(page);
        Page calm("LiveFrame.qml", properties(true), landscape);
        still[i] = frames(calm);
    }
    std::cout << "Frames per second: Plakat " << moving[0] << ", Kern " << moving[1] << ", reduced motion " << still[0]
              << " and " << still[1] << std::endl;
    EXPECT_GT(moving[0], 5);
    EXPECT_LT(moving[0], 35); // 60 with an animation that never rests
    EXPECT_GT(moving[1], 5); // how many it can be depends on the computer
    EXPECT_LT(moving[1], 35);
    EXPECT_LT(still[0], 1);
    EXPECT_LT(still[1], 1);
}

// ---- Pictures to look at, see tools/mobeatz/test.sh shots

TEST_F(MobeatzPosterCoreTest, ScreenshotsInAllZones) {
    const double powers[6] = {qQNaN(), 85, 120, 165, 223, 290};
    for (const char *id : {"poster", "core"}) {
        startWith(id);
        const QString name = id == QByteArray("poster") ? QStringLiteral("plakat") : QStringLiteral("kern");
        const QUrl frame(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml"));
        EvaluationState evaluation; // its button is there in the app
        QVariantMap all = properties();
        all.insert(QStringLiteral("evaluation"), QVariant::fromValue(&evaluation));
        for (int zone = 0; zone <= 5; zone++) {
            train(powers[zone], zone ? pulseIn(zone) : qQNaN(), 58 + 5 * zone, 4 + 2 * zone);
            ASSERT_EQ(zone, live.zone());
            EXPECT_TRUE(Screenshot().save(frame, name + QStringLiteral("-zone%1").arg(zone), all, 1100));
        }
        {
            LiveState state;
            fakeelliptical device(false, false, true);
            for (int i = 0; i < 655; i++) {
                device.advance(1);
                state.update(&device);
            }
            EXPECT_TRUE(Screenshot().save(frame, name + QStringLiteral("-simulation"),
                                          {{QStringLiteral("live"), QVariant::fromValue(&state)}}, 1100));
        }
        train(150, 96, 62, 9, 35999);
        EXPECT_TRUE(Screenshot().save(frame, name + QStringLiteral("-zweistellig-lange-zeit"), properties(), 1100));
    }
}
