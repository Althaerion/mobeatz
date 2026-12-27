#include "Tools/testsettings.h"
#include "viewchecks.h"

class MobeatzLadderTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzLadder")};
    MobeatzLadderTest() {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("ladder"));
        // Limits 120, 132, 145, 157, 170
        settings.qsettings.setValue(HeartZones::restingKey, 58);
        settings.qsettings.setValue(HeartZones::maximumKey, 182);
        settings.qsettings.sync();
        settings.activate();
    }
    static QVariantMap properties(LiveState &live) { return {{QStringLiteral("live"), QVariant::fromValue(&live)}}; }
    static void hold(LiveState &live, StaticTrainer &trainer, double heart, int from, int to) {
        for (int second = from; second <= to; second++) {
            trainer.setHeart(heart);
            trainer.setSeconds(second);
            live.update(&trainer);
        }
    }
    static QByteArray part(const char *name, int zone) { return name + QByteArray::number(zone); }
    /** How many pixels of the curve lie in the floor of a zone. */
    static int curveIn(Page &page, int zone) {
        const QImage image = page.window.grabWindow();
        const double scale = image.width() / double(page.window.width());
        const QRectF box = boxOf(page["past"]).intersected(boxOf(page[part("floor", zone)])).adjusted(1, 0, -14, 0);
        int count = 0;
        for (int y = box.top() * scale; y < box.bottom() * scale; y++)
            for (int x = box.left() * scale; x < box.right() * scale; x++)
                count += image.pixelColor(x, y).lightness() < 60;
        return count;
    }
};

TEST_F(MobeatzLadderTest, ShowsTheValuesOfTheLiveState) {
    LiveState live;
    fakeelliptical device(false, false, true);
    train(live, device, 400);
    Page page("LiveFrame.qml", properties(live), landscape);
    ASSERT_TRUE(page["ladderView"]);
    EXPECT_EQ(live.metric(QStringLiteral("heart"))->text(), page.text("pulse"));
    EXPECT_EQ(live.zoneName(), page.text("zoneName"));
    EXPECT_EQ(QStringLiteral("6:40"), page.text("fieldTime"));
    EXPECT_EQ(live.metric(QStringLiteral("power"))->text(), page.text("field0"));
    EXPECT_EQ(live.metric(QStringLiteral("cadence"))->text(), page.text("field1"));
    EXPECT_EQ(QStringLiteral("14"), page.text("field2"));
    EXPECT_EQ(live.metric(QStringLiteral("efficiency"))->text(), page.text("field3"));
}

TEST_F(MobeatzLadderTest, ShowsMissingValuesAsMissing) {
    LiveState live;
    StaticTrainer trainer(qQNaN(), qQNaN(), 60, 7);
    live.update(&trainer);
    Page page("LiveFrame.qml", properties(live), portrait);
    ASSERT_TRUE(page["ladderView"]);
    EXPECT_EQ(QStringLiteral("–"), page.text("pulse"));
    EXPECT_EQ(QStringLiteral("kein Puls"), page.text("zoneName"));
    EXPECT_EQ(QStringLiteral("–"), page.text("field0"));
    EXPECT_FALSE(page["heartShape"]->isVisible());
}

TEST_F(MobeatzLadderTest, EveryFloorHasItsNameLimitsAndTime) {
    LiveState live;
    StaticTrainer trainer(150, 125, 60, 7);
    hold(live, trainer, 125, 0, 60);
    hold(live, trainer, 150, 61, 180);
    Page page("LiveFrame.qml", properties(live), landscape);
    const QStringList limits{QStringLiteral("bis 131"), QStringLiteral("132–144"), QStringLiteral("145–156"),
                             QStringLiteral("157–169"), QStringLiteral("ab 170")};
    const QStringList times{QStringLiteral("1:00"), QStringLiteral("0:00"), QStringLiteral("2:00"),
                            QStringLiteral("0:00"), QStringLiteral("0:00")};
    for (int zone = 1; zone <= 5; zone++) {
        EXPECT_EQ(HeartZones::name(zone), page.text(part("floorName", zone)));
        EXPECT_EQ(limits.at(zone - 1), page.text(part("floorLimits", zone)));
        EXPECT_EQ(times.at(zone - 1), page.text(part("floorTime", zone)));
    }
    ASSERT_TRUE(page["bar1"] && page["bar3"]);
    EXPECT_NEAR(page["bar3"]->width(), 2 * page["bar1"]->width(), 0.01);
    EXPECT_EQ(0, page["bar5"]->width());

    hold(live, trainer, 175, 181, 183);
    EXPECT_EQ(QStringLiteral("0:03"), page.text("floorTime5"));
    settings.qsettings.setValue(HeartZones::limitsKey, QStringList{"100", "111", "122", "133", "144"});
    live.update(&trainer);
    EXPECT_EQ(QStringLiteral("111–121"), page.text("floorLimits2"));
}

TEST_F(MobeatzLadderTest, ThePulseStandsOnTheFloorOfItsZoneAndNeverLeavesTheLadder) {
    for (const QSize &size : {landscape, portrait}) {
        for (const auto &[heart, zone] : QVector<std::pair<double, int>>{
                 {30, 1}, {100, 1}, {131, 1}, {132, 2}, {144, 2}, {151, 3}, {157, 4}, {169, 4}, {175, 5}, {182, 5}, {230, 5}}) {
            LiveState live;
            StaticTrainer trainer(150, heart, 60, 7);
            hold(live, trainer, heart, 0, 120);
            Page page("LiveFrame.qml", properties(live), size);
            QQuickItem *mark = page["mark"], *ladder = page["ladder"], *floor = page[part("floor", zone)];
            ASSERT_TRUE(mark && ladder && floor);
            EXPECT_TRUE(boxOf(ladder).contains(boxOf(mark))) << heart;
            const double center = boxOf(mark).center().y();
            EXPECT_GE(center, boxOf(floor).top()) << heart;
            EXPECT_LE(center, boxOf(floor).bottom()) << heart;
            QTest::qWait(50);
            EXPECT_GT(curveIn(page, zone), 0) << heart << " of " << size.width();
        }
    }
}

TEST_F(MobeatzLadderTest, ThePointerShowsTheExactHeightOfThePulse) {
    for (const QSize &size : {landscape, portrait}) {
        // The floor of the zone, and how far up in it from 0 to 1
        for (const auto &[heart, zone, part1] : QVector<std::tuple<double, int, double>>{
                 {90, 1, 0}, {132, 2, 0}, {138.5, 2, 0.5}, {145, 3, 0}, {151, 3, 0.5}, {157, 4, 0}, {163.5, 4, 0.5},
                 {170, 5, 0}, {176, 5, 0.5}, {179, 5, 0.75}, {182, 5, 1}, {230, 5, 1}}) {
            LiveState live;
            StaticTrainer trainer(150, heart, 60, 7);
            hold(live, trainer, heart, 0, 120);
            Page page("LiveFrame.qml", properties(live), size);
            QQuickItem *dot = page["pointerDot"], *line = page["pointerLine"];
            ASSERT_TRUE(dot && line);
            const QRectF floor = boxOf(page[part("floor", zone)]), mark = boxOf(page["mark"]);
            const double top = zone == 5 ? page["ladderView"]->property("ladderTop").toDouble() : floor.top();
            EXPECT_NEAR(floor.bottom() - part1 * (floor.bottom() - top), boxOf(dot).center().y(), 5) << heart << " of " << size.width();
            EXPECT_NEAR(boxOf(dot).center().y(), boxOf(line).center().y(), 0.6) << heart;
            EXPECT_LT(boxOf(dot).right(), mark.left()) << heart;
            EXPECT_LE(boxOf(line).left(), boxOf(dot).center().x() + 0.1) << heart;
            EXPECT_GE(boxOf(line).right(), mark.left()) << heart;
            EXPECT_GT(boxOf(dot).left(), boxOf(page["ladderTexts"]).right()) << heart;
        }
    }
}

TEST_F(MobeatzLadderTest, ThereIsNoPointerWithoutAPulse) {
    LiveState live;
    StaticTrainer trainer(150, qQNaN(), 60, 7);
    live.update(&trainer);
    Page page("LiveFrame.qml", properties(live), landscape);
    ASSERT_TRUE(page["pointerDot"] && page["pointerLine"]);
    EXPECT_FALSE(page["pointerDot"]->isVisible());
    EXPECT_FALSE(page["pointerLine"]->isVisible());
}

TEST_F(MobeatzLadderTest, TheCurveFollowsTheTimeWindow) {
    LiveState live;
    StaticTrainer trainer(150, 138, 60, 7);
    hold(live, trainer, 138, 0, 300);
    hold(live, trainer, 163, 301, 600);
    for (const auto &[window, past] : QVector<std::pair<int, bool>>{{60, false}, {900, true}, {0, true}}) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/time_window"), window);
        settings.qsettings.sync();
        Page page("LiveFrame.qml", properties(live), landscape);
        ASSERT_TRUE(page["past"]);
        QTest::qWait(50);
        EXPECT_GT(curveIn(page, 4), 0) << window;
        EXPECT_EQ(past, curveIn(page, 2) > 0) << window;
    }
}

TEST_F(MobeatzLadderTest, KeepsItsPartsApart) {
    expectPartsApart({"mark", "fieldTime", "field0", "field1", "field2", "field3", "controls"});
    expectPartsApart({"ladderTexts", "past", "fieldTime", "field0", "field1", "field2", "field3"});
}

TEST_F(MobeatzLadderTest, NothingMovesWhenTheBadgeAppears) {
    expectTheBadgeMovesNothing({"mark", "floor3", "fieldTime", "field0", "field1", "field2", "field3"});
}

TEST_F(MobeatzLadderTest, EveryMetricFitsIntoEveryField) {
    expectEveryMetricFits({"fieldTime", "field0", "field1", "field2", "field3"});
}

TEST_F(MobeatzLadderTest, GlidesAndBeatsUnlessMotionIsReduced) {
    for (const bool reduced : {false, true}) {
        LiveState live;
        StaticTrainer trainer(150, 140, 60, 7);
        hold(live, trainer, 140, 0, 60);
        QVariantMap all = properties(live);
        all.insert(QStringLiteral("reducedMotion"), reduced);
        Page page("LiveFrame.qml", all, landscape);
        ASSERT_TRUE(page["ladderView"] && page["heartBeat"]);
        EXPECT_EQ(!reduced, beats(page));
        const double before = page["mark"]->y();
        hold(live, trainer, 150, 61, 61);
        EXPECT_EQ(reduced, page["mark"]->y() != before); // at once or on its way
        EXPECT_TRUE(QTest::qWaitFor([&] { return page["mark"]->y() < before - 5; }, 3000));
    }
}

TEST_F(MobeatzLadderTest, StaysAsFastAfterTwoHoursAsAtTheStart) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/time_window"), 0);
    settings.qsettings.sync();
    expectSteadySpeed("ladderView");
}

TEST_F(MobeatzLadderTest, Screenshots) {
    for (const auto &[name, seconds, window] : QVector<std::tuple<const char *, int, int>>{
             {"leiter-start", 25, 300}, {"leiter-mitte", 655, 300}, {"leiter-2h", 7200, 300}, {"leiter-2h-alles", 7200, 0}}) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/time_window"), window);
        settings.qsettings.sync();
        LiveState state;
        fakeelliptical device(false, false, true);
        train(state, device, seconds);
        EXPECT_TRUE(shoot(state, name));
    }
    LiveState empty, high;
    StaticTrainer missing(qQNaN(), qQNaN(), 62, qQNaN()), hard(888, 215, 188, 72);
    empty.update(&missing);
    EXPECT_TRUE(shoot(empty, "leiter-fehlende-werte"));
    hold(high, hard, 80, 0, 60);
    hold(high, hard, 215, 61, 4000);
    settings.qsettings.setValue(QStringLiteral("mobeatz/time_window"), 0);
    settings.qsettings.sync();
    EXPECT_TRUE(shoot(high, "leiter-ueber-maximum"));
}
