#include "Tools/testsettings.h"
#include "appfunctions.h"
#include "viewchecks.h"

namespace {

/** A view and its parts that must not cover each other. A new view belongs here, all tests hold for it then. */
struct View {
    const char *id;
    QVector<const char *> fields;
    QVector<const char *> parts;
};
const QVector<View> views{
    {"landscape", {"fieldTime", "fieldMain", "field0", "field1", "field2"}, {"sun"}},
    {"orbit", {"fieldTime", "field0", "field1", "field2", "field3"}, {"orbit"}},
    {"poster", {"fieldTime", "field0", "field1", "field2", "field3"}, {"pulse", "zoneName"}},
    {"core", {"fieldTime", "field0", "field1", "field2", "field3"}, {"pulse", "zoneName"}},
    {"mountains", {"fieldTime", "field0", "field1", "field2", "field3", "field4"}, {"mark", "caption"}},
    {"ladder", {"fieldTime", "field0", "field1", "field2", "field3"}, {"mark"}},
    {"map", {"fieldTime", "field0", "field1", "field2", "field3", "field4"}, {"plot"}},
    {"cycling", {"fieldTime", "field0", "field1", "field2"}, {"ftpMissing", "pulse"}},
    {"comic", {"fieldTime", "field0", "field1", "field2", "field3"}, {"pulse", "zoneName"}},
    {"horizont", {"fieldTime", "field0", "field1", "field2", "field3"}, {"pulse", "zoneName"}}};
const QVector<const char *> extras{"extraField1", "extraField2"};

// The two more display fields that every view can have
class MobeatzExtraFieldTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzExtraFields")};
    LiveState live;
    MobeatzExtraFieldTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        QStringList all; // with every metric
        for (const AppFunction &function : AppFunctions::table())
            all << function.id;
        AppFunctions().select(all);
        fakeelliptical device(false, false, true);
        train(live, device, 400);
    }

    QVariantMap properties() {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)}, {QStringLiteral("reducedMotion"), true}};
    }
    void startWith(const char *view) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
        settings.qsettings.sync();
    }
    void switchOnEverywhere() { switchExtraFields(settings.qsettings, true); }
    /** A long press, the way of the person to the configuration. */
    static void configure(Page &page) {
        const QPoint at = boxOf(page["field0"]).center().toPoint();
        QTest::mousePress(&page.window, Qt::LeftButton, Qt::NoModifier, at);
        QTest::qWait(1000);
        QTest::mouseRelease(&page.window, Qt::LeftButton, Qt::NoModifier, at);
        QTest::qWait(50);
    }
    static bool shown(const Page &page, const char *name) { return page[name] && page[name]->isVisible(); }
    static QString metricOf(const Page &page, const char *field) {
        return page[field] ? page[field]->property("metricId").toString() : QStringLiteral("not found");
    }
};

TEST_F(MobeatzExtraFieldTest, AreOffUntilTheyAreSwitchedOnWhereFieldsAreAssigned) {
    for (const View &view : views) {
        startWith(view.id);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(), size);
            EXPECT_FALSE(shown(page, "extraField1")) << view.id;
            configure(page);
            EXPECT_EQ(QStringLiteral("Zwei Felder mehr"), page.text("extraButton"));
            page.click("extraButton");
            QTest::qWait(50);
            page.click("doneButton");
            QTest::qWait(50);
            ASSERT_TRUE(shown(page, "extraField1") && shown(page, "extraField2")) << view.id;
            EXPECT_EQ(QStringLiteral("distance"), metricOf(page, "extraField1"));
            EXPECT_EQ(QStringLiteral("calories"), metricOf(page, "extraField2"));
            EXPECT_EQ(live.metric(QStringLiteral("distance"))->text(), page.text("extraField1"));
        }
    }
}

TEST_F(MobeatzExtraFieldTest, AreAssignedLikeTheOthersAndKeepTheirMetricsWhenTheyAreSwitchedOff) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/fields/landscape/landscape"), QStringLiteral("{\"bottom1\":\"averagePower\"}"));
    settings.qsettings.sync();
    {
        Page page("LiveFrame.qml", properties(), landscape);
        configure(page);
        page.click("extraButton");
        QTest::qWait(50);
        EXPECT_EQ(QStringLiteral("averagePower"), metricOf(page, "field0")) << "what was assigned before stays";
        page.click("extraField1");
        page.click("pickButton");
        QTest::qWait(50);
        page["searchText"]->setProperty("text", QStringLiteral("zone 1"));
        QTest::qWait(50);
        page.click("choice_zoneTime1");
        page.click("extraField2");
        page.click("field1");
        EXPECT_EQ(QStringLiteral("zoneTime1"), metricOf(page, "extraField1"));
        EXPECT_EQ(QStringLiteral("resistance"), metricOf(page, "extraField2"));
        EXPECT_EQ(QStringLiteral("calories"), metricOf(page, "field1"));
        page.click("extraField1");
        EXPECT_EQ(QStringLiteral("Zwei Felder weniger"), page.text("extraButton"));
        page.click("extraButton");
        QTest::qWait(50);
        EXPECT_FALSE(shown(page, "extraField1"));
        EXPECT_FALSE(page["pickButton"]->isEnabled()) << "the selected field is gone";
        EXPECT_EQ(QStringLiteral("averagePower"), metricOf(page, "field0"));
        page.click("extraButton");
    }
    settings.qsettings.sync();
    Page again("LiveFrame.qml", properties(), landscape);
    ASSERT_TRUE(shown(again, "extraField1"));
    EXPECT_EQ(QStringLiteral("zoneTime1"), metricOf(again, "extraField1"));
    EXPECT_EQ(QStringLiteral("resistance"), metricOf(again, "extraField2"));
}

TEST_F(MobeatzExtraFieldTest, AreSwitchedForEachViewAndOrientationOnTheirOwn) {
    const auto toggle = [&](const QSize &size) {
        Page page("LiveFrame.qml", properties(), size);
        configure(page);
        page.click("extraButton");
        settings.qsettings.sync();
    };
    startWith("orbit");
    toggle(portrait);
    {
        Page page("LiveFrame.qml", properties(), portrait);
        EXPECT_TRUE(shown(page, "extraField1"));
        page.window.resize(landscape); // turning the phone
        page.item->setSize(landscape);
        QTest::qWait(50);
        EXPECT_FALSE(shown(page, "extraField1"));
    }
    toggle(portrait); // and off again, also after a restart
    Page off("LiveFrame.qml", properties(), portrait);
    EXPECT_FALSE(shown(off, "extraField1"));
    toggle(landscape);
    startWith("ladder");
    Page other("LiveFrame.qml", properties(), landscape);
    EXPECT_FALSE(shown(other, "extraField1"));
}

// In the whole screen, and beside or above the bar that sets the resistance, with a camera and system bars
TEST_F(MobeatzExtraFieldTest, EveryViewStaysReadableAndKeepsItsPartsApart) {
    switchOnEverywhere();
    struct Screen { QSize size; int left, top, bottom; };
    const QVector<Screen> screens{{landscape, 0, 0, 0}, {landscape, 60, 0, 24}, {{788, 427}, 0, 0, 24},
                                  {portrait, 0, 0, 0},  {portrait, 0, 60, 24},  {{427, 840}, 0, 60, 0}};
    for (const QVector<double> &v : {QVector<double>{5, 45, 5, 5}, {150, 141, 70, 12}, {999, 230, 188, 100}}) {
        LiveState state;
        StaticTrainer trainer(v.at(0), v.at(1), v.at(2), v.at(3));
        trainer.setProperty(LiveState::simulatedProperty, true); // with the badge
        trainer.setSeconds(35999);
        state.update(&trainer);
        for (const View &view : views) {
            startWith(view.id);
            for (const Screen &screen : screens) {
                Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(&state)},
                                            {QStringLiteral("reducedMotion"), true},
                                            {QStringLiteral("insetLeft"), screen.left},
                                            {QStringLiteral("insetTop"), screen.top},
                                            {QStringLiteral("insetBottom"), screen.bottom}}, screen.size);
                const QString where = QStringLiteral("%1 in %2x%3, insets %4, power %5").arg(QLatin1String(view.id)).arg(screen.size.width())
                                          .arg(screen.size.height()).arg(screen.left + screen.top + screen.bottom).arg(v.at(0));
                QVector<const char *> fields = view.fields + extras;
                for (const char *name : fields) {
                    ASSERT_TRUE(shown(page, name)) << qPrintable(where) << " " << name;
                    page[name]->setProperty("standardLabel", true); // as with another metric
                }
                QTest::qWait(30);
                for (const char *name : fields)
                    EXPECT_GE(page[name]->property("size").toDouble(), 30) << qPrintable(where) << " " << name;
                const QRectF free = QRectF(QPointF(0, 0), screen.size).adjusted(screen.left, screen.top, 0, -screen.bottom);
                const QVector<const char *> parts = fields + view.parts + QVector<const char *>{"pauseButton", "moreButton", "badge"};
                for (int i = 0; i < parts.size(); i++) {
                    const QRectF part = boxOf(page[parts.at(i)]);
                    EXPECT_TRUE(free.contains(part)) << qPrintable(where) << " " << parts.at(i);
                    for (int k = 0; k < i; k++)
                        EXPECT_FALSE(part.intersects(boxOf(page[parts.at(k)]))) << qPrintable(where) << " " << parts.at(i) << " over " << parts.at(k);
                }
            }
        }
    }
}

TEST_F(MobeatzExtraFieldTest, EveryMetricFitsIntoThem) {
    switchOnEverywhere();
    for (const View &view : views) {
        startWith(view.id);
        expectEveryMetricFits(extras);
    }
}

// The texts stand on the color that the view gives them
TEST_F(MobeatzExtraFieldTest, HaveEnoughContrastInEveryViewAndZone) {
    switchOnEverywhere();
    const auto part = [](double v) { return v <= 0.03928 ? v / 12.92 : qPow((v + 0.055) / 1.055, 2.4); };
    const auto luminance = [&](const QColor &c) { return 0.2126 * part(c.redF()) + 0.7152 * part(c.greenF()) + 0.0722 * part(c.blueF()); };
    for (const View &view : views) {
        startWith(view.id);
        Page page("LiveFrame.qml", properties(), landscape);
        for (int pulse = 0; pulse <= 200; pulse += pulse ? 4 : 80) {
            StaticTrainer trainer(150, pulse ? pulse : qQNaN(), 70, 12);
            trainer.setSeconds(500 + pulse);
            live.update(&trainer);
            const double ground = luminance(page["extraGround"]->property("color").value<QColor>()) + 0.05;
            for (const char *ink : {"ink", "labelInk"}) {
                const double text = luminance(page["extraField1"]->property(ink).value<QColor>()) + 0.05;
                EXPECT_GE(qMax(ground, text) / qMin(ground, text), 4.5) << view.id << ", pulse " << pulse << " " << ink;
            }
        }
    }
}

// ---- Pictures to look at, see tools/mobeatz/test.sh shots

TEST_F(MobeatzExtraFieldTest, Screenshots) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
        GTEST_SKIP();
    for (const bool on : {false, true}) {
        if (on)
            switchOnEverywhere();
        for (const View &view : views) {
            startWith(view.id);
            EXPECT_TRUE(shoot(live, qPrintable(QStringLiteral("zusatzfelder-%1-%2").arg(QLatin1String(view.id), on ? QStringLiteral("mit") : QStringLiteral("ohne")))));
        }
    }
    startWith("landscape");
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", properties(), size);
        configure(page);
        EXPECT_TRUE(page.window.grabWindow().save(QStringLiteral("%1/zusatzfelder-belegen-%2.png").arg(
            qEnvironmentVariable("MOBEATZ_SHOTS"), size == landscape ? QStringLiteral("quer") : QStringLiteral("hochkant"))));
    }
}

} // namespace
