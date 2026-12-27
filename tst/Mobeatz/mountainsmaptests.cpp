#include "ellipticalsimulation.h"
#include "plantraining.h"
#include "trainingfiles.h"
#include "viewchecks.h"

#include <memory>

namespace {

/** The views Gebirge and Karte, both with the trainings before. */
class MobeatzMountainsMapTest : public PlanTraining {
  protected:
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    EvaluationState evaluation;
    QDateTime today = QDateTime::currentDateTime();

    MobeatzMountainsMapTest() {
        // Limits 120, 132, 145, 157, 170
        settings.qsettings.setValue(HeartZones::restingKey, 58);
        settings.qsettings.setValue(HeartZones::maximumKey, 182);
        store = std::make_unique<TrainingStore>(folder.path());
        live.earlier()->setStore(store.get());
    }
    void show(const char *view, int window = 300) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
        settings.qsettings.setValue(QStringLiteral("mobeatz/time_window"), window);
        settings.qsettings.sync();
    }
    QVariantMap properties(bool reduced = true) {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)},
                {QStringLiteral("evaluation"), QVariant::fromValue(&evaluation)},
                {QStringLiteral("templates"), true},
                {QStringLiteral("reducedMotion"), reduced}};
    }
    QString add(int daysAgo, double power, double heart = 120, int seconds = 1200) {
        const QString id = storeTraining(*store, today.addDays(-daysAgo), seconds, [=](int) { return TrainingSecond{power, heart, 60, 6}; });
        live.earlier()->trainingStarted(); // it is not the one on the screen
        return id;
    }
    /** The simulated training, the longer ago the weaker and mostly shorter. */
    void addSimulated(int count) {
        for (int day = count; day >= 1; day--) {
            EllipticalSimulation simulation;
            simulation.restart();
            const double gain = 0.95 - day * 0.016;
            storeTraining(*store, today.addDays(-3 * day), 1800 - day * 37 % 600, [&](int) {
                simulation.advance(false);
                return TrainingSecond{simulation.power() * gain, simulation.heart() + day * 0.4, simulation.cadence(), simulation.resistance()};
            });
        }
        live.earlier()->trainingStarted(); // the last one is not the one on the screen
    }
    void read() {
        live.earlier()->open();
        ASSERT_TRUE(QTest::qWaitFor([&] { return !live.earlier()->loading(); }, 60000));
    }
    void trainWith(StaticTrainer &steady, int from, int to) {
        for (int i = from; i <= to; i++) {
            steady.setSeconds(i);
            live.update(&steady);
        }
    }
    void trainSimulated(int seconds) {
        trainer->clearStats();
        for (int i = 0; i < seconds; i++) {
            trainer->advance(1);
            live.update(trainer);
        }
    }
    static QRectF box(Page &page, const char *name) {
        QQuickItem *item = page[name];
        EXPECT_TRUE(item) << name;
        return item ? boxOf(item) : QRectF();
    }
    static int visibleDots(Page &page, const char *name) {
        int count = 0;
        const std::function<void(QQuickItem *)> look = [&](QQuickItem *item) {
            count += item->objectName() == QLatin1String(name) && item->isVisible();
            for (QQuickItem *child : item->childItems())
                look(child);
        };
        look(page["plot"]);
        return count;
    }
    static QColor pixel(Page &page, const QPointF &point) {
        const QImage image = page.window.grabWindow();
        return image.pixelColor((point * image.width() / double(page.window.width())).toPoint());
    }
    static double call(QQuickItem *view, const char *function, double a, double b) {
        QVariant result;
        QMetaObject::invokeMethod(view, function, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, a), Q_ARG(QVariant, b));
        return result.toDouble();
    }
    static double call(QQuickItem *view, const char *function, double a) {
        QVariant result;
        QMetaObject::invokeMethod(view, function, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, a));
        return result.toDouble();
    }
    static QColor minuteColor(Page &page, double second) {
        QVariant result;
        QMetaObject::invokeMethod(page["mapView"], "minuteColor", Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, second));
        return result.value<QColor>();
    }
    /** The shown dots or lines of the map, in the order of their training. */
    static QVector<QQuickItem *> shown(Page &page, const char *name) {
        QVector<QQuickItem *> all;
        const std::function<void(QQuickItem *)> look = [&](QQuickItem *item) {
            if (item->objectName() == QLatin1String(name) && item->isVisible())
                all.append(item);
            for (QQuickItem *child : item->childItems())
                look(child);
        };
        look(page["plot"]);
        const char *property = qstrcmp(name, "line") == 0 ? "to" : "second";
        std::sort(all.begin(), all.end(), [=](QQuickItem *a, QQuickItem *b) {
            return a->property(property).toDouble() < b->property(property).toDouble();
        });
        return all;
    }
    static QColor colorOf(QQuickItem *item) { return item->property("color").value<QColor>(); }
    static void expectNear(const QColor &expected, const QColor &actual, const char *what) {
        EXPECT_NEAR(expected.red(), actual.red(), 3) << what;
        EXPECT_NEAR(expected.green(), actual.green(), 3) << what;
        EXPECT_NEAR(expected.blue(), actual.blue(), 3) << what;
    }
};

const QVector<const char *> fields{"field0", "field1", "field2", "field3", "field4", "fieldTime"};

// ---------------------------------------------------------------------------------------------------------- Gebirge

TEST_F(MobeatzMountainsMapTest, MountainsShowTheValuesOfTheLiveState) {
    show("mountains");
    trainSimulated(400);
    Page page("LiveFrame.qml", properties(), landscape);
    ASSERT_TRUE(page["mountainsView"]);
    const char *metrics[] = {"heart", "power", "cadence", "resistance", "efficiency", "elapsed"};
    for (int i = 0; i < 6; i++)
        EXPECT_EQ(text(metrics[i]), page.text(fields.at(i))) << metrics[i];
    EXPECT_EQ(live.zoneName(), page.text("zoneName"));
    EXPECT_FALSE(page["timeWindowButton"]->isVisible());
}

TEST_F(MobeatzMountainsMapTest, MountainsHaveARidgeForEveryEarlierTraining) {
    show("mountains");
    StaticTrainer steady(200, 138, 60, 7);
    trainWith(steady, 0, 300);
    int added = 0;
    for (const int count : {0, 1, 3, 18}) {
        for (; added < count; added++)
            add(30 - added, 150);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(), size);
            ASSERT_TRUE(QTest::qWaitFor([&] { return live.earlier()->courses().size() == count; }, 60000));
            QTest::qWait(100);
            const QString text = page.text("caption");
            EXPECT_EQ(count == 0   ? QStringLiteral("Deine nächsten Trainings stehen dann dahinter")
                      : count == 1 ? QStringLiteral("Dahinter: dein letztes Training")
                                   : QStringLiteral("Dahinter: deine letzten %1 Trainings").arg(count), text);
            EXPECT_EQ(count > 0, page["ridge0"] != nullptr);
            if (count > 0)
                EXPECT_TRUE(page[("ridge" + QByteArray::number(count - 1)).constData()]);
            // The training of today is high enough to be seen in every case
            QQuickItem *view = page["mountainsView"];
            const double base = call(view, "yOf", 1, 0), top = call(view, "yOf", 1, 200);
            EXPECT_GT(base - top, size.height() * 0.2) << count;
            const double x = call(view, "xOf", 1, 150);
            EXPECT_EQ(QColor("#57b56a").rgb(), pixel(page, {x, (base + top) / 2}).rgb()) << count << size.width();
            if (count > 0) { // the farthest one, a dark line on the ground
                const double place = call(view, "placeOf", 0), middle = view->property("timeScale").toDouble() / 2;
                const double y = call(view, "yOf", place, 150);
                int darkest = 255;
                for (double off = -1.5; off <= 1.5; off += 0.5)
                    darkest = qMin(darkest, pixel(page, {call(view, "xOf", place, middle), y + off}).lightness());
                EXPECT_LT(darkest, 215) << count << size.width();
                EXPECT_GT(y, box(page, "caption").bottom()) << count << size.width();
            }
        }
    }
}

TEST_F(MobeatzMountainsMapTest, MountainsKeepExtremeAndLongTrainingsInThePicture) {
    show("mountains");
    add(2, 900, 120, 5400);
    add(1, 60, 120, 60);
    read();
    StaticTrainer steady(999, 230, 60, 7);
    trainWith(steady, 0, 6000);
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", properties(), size);
        QTest::qWait(100);
        QQuickItem *view = page["mountainsView"];
        EXPECT_GE(call(view, "yOf", 1, 999), box(page, "caption").bottom());
        EXPECT_GE(call(view, "yOf", call(view, "placeOf", 0), 900), box(page, "caption").bottom());
        EXPECT_LE(call(view, "xOf", 1, 6000), size.width());
        EXPECT_TRUE(QRectF(QPointF(0, 0), size).contains(box(page, "mark")));
    }
}

TEST_F(MobeatzMountainsMapTest, MountainsShowTheTemplateOnceInFrontOfTheOthers) {
    show("mountains");
    const QString oldest = add(3, 100);
    add(2, 120);
    add(1, 140);
    ASSERT_TRUE(live.templateTraining()->load(store->load(oldest)));
    read();
    trainSimulated(300);
    Page page("LiveFrame.qml", properties(), landscape);
    EXPECT_EQ(QStringLiteral("Dahinter: die Vorlage und deine letzten 2 Trainings"), page.text("caption"));
    ASSERT_TRUE(page["ridge2"]);
    EXPECT_FALSE(page["ridge3"]);
    EXPECT_FALSE(page["ridge1"]->property("template").toBool());
    EXPECT_TRUE(page["ridge2"]->property("template").toBool());
    live.templateTraining()->clear();
    QTest::qWait(50);
    EXPECT_EQ(QStringLiteral("Dahinter: deine letzten 3 Trainings"), page.text("caption"));
}

TEST_F(MobeatzMountainsMapTest, MissingValuesAreMissing) {
    StaticTrainer missing(qQNaN(), qQNaN(), 62, 7);
    trainWith(missing, 0, 5);
    for (const char *view : {"mountains", "map"}) {
        show(view);
        Page page("LiveFrame.qml", properties(), portrait);
        EXPECT_EQ(QStringLiteral("kein Puls"), page.text("zoneName")) << view;
        EXPECT_EQ(QStringLiteral("–"), page.text("field0")) << view;
        EXPECT_EQ(QStringLiteral("–"), page.text(view == QByteArray("map") ? "field2" : "field1")) << view;
        EXPECT_FALSE(page["heartShape"]->isVisible()) << view;
    }
}

// ------------------------------------------------------------------------------------------------------------ Karte

TEST_F(MobeatzMountainsMapTest, MapShowsTheValuesOfTheLiveState) {
    show("map");
    trainSimulated(400);
    Page page("LiveFrame.qml", properties(), landscape);
    ASSERT_TRUE(page["mapView"]);
    const char *metrics[] = {"efficiency", "heart", "power", "cadence", "resistance", "elapsed"};
    for (int i = 0; i < 6; i++)
        EXPECT_EQ(text(metrics[i]), page.text(fields.at(i))) << metrics[i];
    EXPECT_EQ(live.zoneName(), page.text("zoneName"));
    EXPECT_TRUE(page["timeWindowButton"]->isVisible());
}

// Without a template: the last trainings, without them this one
TEST_F(MobeatzMountainsMapTest, MapComparesWithTheTemplateOrTheOwnAverage) {
    show("map");
    StaticTrainer steady(150, 120, 60, 7);
    trainWith(steady, 0, 300);
    {
        Page page("LiveFrame.qml", properties(), landscape);
        EXPECT_NEAR(1.25, page["mapView"]->property("standard").toDouble(), 0.001);
        EXPECT_EQ(QStringLiteral("als im Schnitt dieses Trainings"), page.text("standardName"));
    }
    add(3, 120, 120);
    const QString last = add(2, 96, 120);
    Page page("LiveFrame.qml", properties(), landscape);
    ASSERT_TRUE(QTest::qWaitFor([&] { return page.text("standardName").contains("2 Trainings"); }, 5000));
    EXPECT_EQ(QStringLiteral("als im Schnitt der letzten 2 Trainings"), page.text("standardName"));
    EXPECT_NEAR(0.9, page["mapView"]->property("standard").toDouble(), 0.01);
    EXPECT_EQ(0, visibleDots(page, "templateDot"));

    ASSERT_TRUE(live.templateTraining()->load(store->load(last)));
    QTest::qWait(50);
    EXPECT_NEAR(0.8, page["mapView"]->property("standard").toDouble(), 0.01);
    EXPECT_EQ(QStringLiteral("als bei der Vorlage"), page.text("standardName"));
    EXPECT_GT(visibleDots(page, "templateDot"), 100);
}

// Up to the same second: at the start of a training everybody has a low pulse
TEST_F(MobeatzMountainsMapTest, MapTakesTheTemplateUpToTheSameSecond) {
    show("map");
    const QString id = storeTraining(*store, today.addDays(-1), 1000, [](int second) {
        return second < 500 ? TrainingSecond{100, 100, 60, 6} : TrainingSecond{100, 200, 60, 6};
    });
    ASSERT_TRUE(live.templateTraining()->load(store->load(id)));
    StaticTrainer steady(150, 120, 60, 7);
    trainWith(steady, 0, 300);
    Page page("LiveFrame.qml", properties(), landscape);
    EXPECT_NEAR(1, page["mapView"]->property("standard").toDouble(), 0.01);
    trainWith(steady, 301, 1500); // after its end the whole
    EXPECT_NEAR(100 / 150., page["mapView"]->property("standard").toDouble(), 0.01);
}

TEST_F(MobeatzMountainsMapTest, MapMarksWhereOneIsFitter) {
    show("map");
    add(1, 120, 120);
    read();
    for (const auto &[watts, fitter] : QVector<QPair<double, bool>>{{170, true}, {80, false}}) {
        live.clear();
        StaticTrainer steady(watts, 130, 60, 7);
        trainWith(steady, 0, 60);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(), size);
            QTest::qWait(100);
            QQuickItem *view = page["mapView"];
            const QRectF plot = box(page, "plot"), mark = box(page, "mark");
            EXPECT_NEAR(plot.left() + call(view, "xOf", watts), mark.center().x(), 1);
            EXPECT_NEAR(plot.top() + call(view, "yOf", 130), mark.center().y(), 1);
            // Beside the mark, away from the name of the zone
            const QColor ground = pixel(page, mark.center() + QPointF(0, 30));
            EXPECT_EQ(fitter, ground.rgb() == QColor("#13666a").rgb()) << watts << size.width();
            EXPECT_EQ(!fitter, ground.rgb() == QColor("#0b4a4f").rgb()) << watts << size.width();
        }
    }
}

TEST_F(MobeatzMountainsMapTest, MapKeepsExtremeValuesInThePicture) {
    show("map", 60);
    add(1, 120, 120);
    read();
    for (const auto &[watts, heart] : QVector<QPair<double, double>>{{999, 230}, {5, 35}, {999, 40}, {8, 220}}) {
        live.clear();
        StaticTrainer usual(120, 130, 60, 7), extreme(watts, heart, 60, 7);
        trainWith(usual, 0, 100);
        trainWith(extreme, 101, 110);
        trainWith(usual, 111, 300);
        trainWith(extreme, 301, 330);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(), size);
            QTest::qWait(50);
            QQuickItem *view = page["mapView"];
            for (const auto &[w, h] : QVector<QPair<double, double>>{{watts, heart}, {120, 130}}) {
                EXPECT_GE(call(view, "xOf", w), 0) << w;
                EXPECT_LE(call(view, "xOf", w), page["plot"]->width()) << w;
                EXPECT_GE(call(view, "yOf", h), 0) << h;
                EXPECT_LE(call(view, "yOf", h), page["plot"]->height()) << h;
            }
            EXPECT_TRUE(box(page, "plot").contains(box(page, "mark"))) << watts;
            EXPECT_TRUE(box(page, "plot").contains(box(page, "zoneBox"))) << watts;
        }
    }
}

TEST_F(MobeatzMountainsMapTest, MapFollowsTheTimeWindow) {
    StaticTrainer steady(120, 130, 60, 7);
    trainWith(steady, 0, 200);
    show("map", 60);
    EXPECT_NEAR(61, [&] { Page page("LiveFrame.qml", properties(), landscape); return visibleDots(page, "dot"); }(), 1);
    show("map", 0);
    EXPECT_NEAR(201, [&] { Page page("LiveFrame.qml", properties(), landscape); return visibleDots(page, "dot"); }(), 1);
}

// The line of the average moves a little every second, the axes must not move with it
TEST_F(MobeatzMountainsMapTest, MapDoesNotJumpBetweenTwoScales) {
    show("map");
    Page page("LiveFrame.qml", properties(), landscape);
    trainSimulated(1);
    QVector<double> scales;
    int changes = 0;
    for (int i = 0; i < 1500; i++) {
        trainer->advance(1);
        live.update(trainer);
        const QVector<double> next{page["mapView"]->property("fromWatts").toDouble(), page["mapView"]->property("toWatts").toDouble(),
                                   page["mapView"]->property("fromBpm").toDouble(), page["mapView"]->property("toBpm").toDouble()};
        changes += !scales.isEmpty() && next != scales;
        scales = next;
    }
    EXPECT_LE(changes, 14);
}

// Lila, blue, green, yellow, orange, red, then lila again. Blue to red as in the curve after the training
TEST_F(MobeatzMountainsMapTest, MapGivesEveryMinuteItsColor) {
    show("map");
    Page page("LiveFrame.qml", properties(), landscape);
    const char *colors[] = {"#b478ff", "#5b7cff", "#4fd46a", "#f4e04d", "#ff9838", "#ff4b55", "#b478ff"};
    for (int minute = 0; minute < 7; minute++)
        expectNear(QColor(colors[minute]), minuteColor(page, minute * 60 + 30), colors[minute]);
    // Soft from one to the next
    expectNear(QColor(136, 122, 255), minuteColor(page, 60), "between lila and blue");
    expectNear(minuteColor(page, 59.9), minuteColor(page, 60.1), "no step at the minute");
}

TEST_F(MobeatzMountainsMapTest, MapPaintsEarlierRoundsPaler) {
    show("map", 0);
    trainSimulated(391);
    Page page("LiveFrame.qml", properties(), landscape);
    const QVector<QQuickItem *> dots = shown(page, "dot");
    ASSERT_GT(dots.size(), 100);
    const QColor ground("#0b4a4f");
    const auto strength = [&](QQuickItem *dot) { // how far from the ground, red tells it for lila
        const QColor full = minuteColor(page, dot->property("second").toDouble());
        return double(colorOf(dot).red() - ground.red()) / (full.red() - ground.red());
    };
    EXPECT_NEAR(1, strength(dots.last()), 0.02); // lila of the second round
    EXPECT_LT(strength(dots.at(15)), 0.75);      // lila of the first round
    EXPECT_GT(strength(dots.at(15)), 0.35);      // still to be seen
}

TEST_F(MobeatzMountainsMapTest, MapConnectsTheDotsWithThinLines) {
    show("map", 0);
    trainSimulated(150);
    Page page("LiveFrame.qml", properties(), landscape);
    const QVector<QQuickItem *> dots = shown(page, "dot"), lines = shown(page, "line");
    ASSERT_GT(dots.size(), 100);
    ASSERT_EQ(dots.size() - 1, lines.size());
    for (const int i : {0, 70, lines.size() - 1}) {
        QQuickItem *line = lines.at(i);
        EXPECT_LE(line->height(), 1);
        EXPECT_EQ(colorOf(dots.at(i + 1)), colorOf(line)) << i;
        const QPointF start = line->mapToItem(dots.at(i)->parentItem(), QPointF(0, line->height() / 2));
        const QPointF end = line->mapToItem(dots.at(i)->parentItem(), QPointF(line->width(), line->height() / 2));
        const auto center = [](QQuickItem *dot) { return dot->position() + QPointF(dot->width() / 2, dot->height() / 2); };
        EXPECT_LT(QLineF(start, center(dots.at(i))).length(), 1) << i;
        EXPECT_LT(QLineF(end, center(dots.at(i + 1))).length(), 1) << i;
    }
}

TEST_F(MobeatzMountainsMapTest, MapDrawsNoLineAcrossAPauseOrAGap) {
    show("map", 0);
    StaticTrainer steady(150, 130, 60, 7), stronger(200, 140, 60, 7), silent(qQNaN(), qQNaN(), 60, 7);
    trainWith(steady, 0, 60);
    steady.setPaused(true);
    live.update(&steady);
    steady.setPaused(false);
    trainWith(steady, 61, 100);
    {
        Page page("LiveFrame.qml", properties(), landscape);
        const QVector<QQuickItem *> lines = shown(page, "line");
        EXPECT_EQ(shown(page, "dot").size() - 2, lines.size());
        for (QQuickItem *line : lines)
            EXPECT_FALSE(line->property("from").toDouble() <= 60 && line->property("to").toDouble() > 60);
    }
    trainWith(silent, 101, 130);
    trainWith(stronger, 131, 160);
    Page page("LiveFrame.qml", properties(), landscape);
    const QVector<QQuickItem *> lines = shown(page, "line");
    EXPECT_EQ(shown(page, "dot").size() - 3, lines.size());
    for (QQuickItem *line : lines)
        EXPECT_FALSE(line->property("from").toDouble() <= 100 && line->property("to").toDouble() > 131);
}

// ------------------------------------------------------------------------------------------------------------- Both

TEST_F(MobeatzMountainsMapTest, KeepTheirPartsApart) {
    show("mountains");
    expectPartsApart(QVector<const char *>{"controls", "caption", "mark"} + fields);
    show("map");
    // "controls" is the box around them, it also covers free room beside the badge
    expectPartsApart(QVector<const char *>{"pauseButton", "timeWindowButton", "evaluationButton", "badge", "plot"} + fields);
}

TEST_F(MobeatzMountainsMapTest, NothingMovesWhenTheBadgeAppears) {
    for (const char *view : {"mountains", "map"}) {
        show(view);
        expectTheBadgeMovesNothing(fields);
    }
}

TEST_F(MobeatzMountainsMapTest, EveryMetricFitsIntoEveryField) {
    for (const char *view : {"mountains", "map"}) {
        show(view);
        expectEveryMetricFits(fields);
    }
}

// With a plan, a template and the button of the devices, also beside the bar of the pulse control
TEST_F(MobeatzMountainsMapTest, KeepTheButtonsFree) {
    add(1, 130);
    read();
    ASSERT_TRUE(live.templateTraining()->load(store->load(add(2, 120))));
    load({{4, {section(300, PlanSection::Resistance, 14)}}});
    begin();
    run(400);
    for (const char *view : {"mountains", "map"}) {
        show(view);
        for (const bool simulated : {false, true}) {
            trainer->setProperty(LiveState::simulatedProperty, simulated);
            live.update(trainer);
            for (const QSize &size : {landscape, portrait, QSize(788, 427), QSize(427, 840)}) {
                Page page("LiveFrame.qml", properties(), size);
                QTest::qWait(50);
                EXPECT_EQ(QStringLiteral("Stufe 14, dann Stufe 14"), textOf(page["fieldTime"], "label")) << view;
                EXPECT_EQ(!simulated, page["devicesButton"]->isVisible());
                QVector<const char *> parts = fields;
                parts.append(view == QByteArray("map") ? "plot" : "mark");
                for (int i = 0; i < parts.size(); i++) {
                    const QRectF part = box(page, parts.at(i));
                    EXPECT_GE(part.width(), i == 5 ? 60 : 70) << view << " " << parts.at(i) << " " << size.width();
                    EXPECT_GE(part.height(), 26) << view << " " << parts.at(i) << " " << size.width();
                    EXPECT_TRUE(QRectF(QPointF(0, 0), size).contains(part)) << view << " " << parts.at(i) << " " << size.width();
                    for (const char *button : {"templateButton", "skipButton", "evaluationButton", "pauseButton", "badge", "devicesButton"})
                        if (page[button]->isVisible())
                            EXPECT_FALSE(box(page, button).intersects(part))
                                << view << " " << parts.at(i) << " " << button << " " << size.width();
                    for (int k = 0; k < i; k++)
                        EXPECT_FALSE(part.intersects(box(page, parts.at(k))))
                            << view << " " << parts.at(i) << " over " << parts.at(k) << " " << size.width();
                }
            }
        }
    }
}

TEST_F(MobeatzMountainsMapTest, BeatUnlessMotionIsReduced) {
    for (const char *view : {"mountains", "map"}) {
        show(view);
        for (const bool reduced : {false, true}) {
            live.clear();
            StaticTrainer steady(120, 130, 60, 7), stronger(190, 130, 60, 7);
            trainWith(steady, 0, 60);
            Page page("LiveFrame.qml", properties(reduced), landscape);
            EXPECT_EQ(!reduced, beats(page)) << view;
            const auto place = [&] { return view == QByteArray("map") ? page["mark"]->x() : page["mark"]->y(); };
            const double before = place();
            trainWith(stronger, 61, 61);
            EXPECT_EQ(reduced, place() != before) << view; // at once or on its way
            EXPECT_TRUE(QTest::qWaitFor([&] { return place() != before; }, 3000)) << view;
        }
    }
}

TEST_F(MobeatzMountainsMapTest, StayAsFastAfterTwoHoursAsAtTheStart) {
    show("mountains");
    expectSteadySpeed("mountainsView");
    show("map", 0);
    expectSteadySpeed("mapView");
}

TEST_F(MobeatzMountainsMapTest, Screenshots) {
    const QUrl frame(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml"));
    const auto save = [&](const QString &name) { EXPECT_TRUE(Screenshot().save(frame, name, properties())); };
    const auto both = [&](const QString &name) {
        show("mountains");
        save("gebirge-" + name);
        show("map");
        save("karte-" + name);
    };
    // The colors after 3, 20 and 90 minutes, the whole training and the last 5 minutes
    int trained = 0;
    for (const int minutes : {3, 20, 90}) {
        for (; trained < minutes * 60; trained++) {
            trainer->advance(1);
            live.update(trainer);
        }
        for (const int window : {0, 300}) {
            show("map", window);
            save(QStringLiteral("karte-%1min-%2").arg(minutes).arg(window ? "5min" : "alles"));
        }
    }
    live.clear();
    trainSimulated(655);
    both("ohne-fruehere");
    addSimulated(1);
    read();
    both("ein-frueheres");
    addSimulated(3);
    ASSERT_TRUE(QTest::qWaitFor([&] { return live.earlier()->count() == 3 && !live.earlier()->loading(); }, 60000));
    both("drei-fruehere");
    addSimulated(18);
    ASSERT_TRUE(QTest::qWaitFor([&] { return live.earlier()->courses().size() == 18; }, 60000));
    both("18-fruehere");
    ASSERT_TRUE(live.templateTraining()->load(store->load(live.earlier()->courses().at(12).toMap()["id"].toString())));
    trainer->setProperty(LiveState::simulatedProperty, false); // with the button of the devices
    live.update(trainer);
    both("vorlage-trainer");
    live.clear();
    load({{1, {section(300, PlanSection::Resistance, 6)}},
          {5, {section(120, PlanSection::Resistance, 14), section(120, PlanSection::Resistance, 7)}}});
    begin();
    run(400);
    both("vorlage-vorgabe");
    live.templateTraining()->clear();
    live.clear();
    StaticTrainer start(60, 88, 50, 5), missing(qQNaN(), qQNaN(), 62, qQNaN()), hard(888, 215, 188, 72);
    trainWith(start, 0, 8);
    both("start");
    live.clear();
    trainWith(missing, 0, 5);
    both("fehlende-werte");
    live.clear();
    trainWith(start, 0, 100);
    trainWith(hard, 101, 7200);
    both("extrem-2h");
}

} // namespace
