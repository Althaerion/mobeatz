#include "Tools/testsettings.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "livestate.h"
#include "page.h"
#include "screenshot.h"
#include "statictrainer.h"
#include "viewchecks.h"

#include <QtMath>

class MobeatzOrbitTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzOrbit")};
    LiveState live;
    MobeatzOrbitTest() {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("orbit"));
        settings.qsettings.sync();
        settings.activate();
    }
    QVariantMap properties() { return {{QStringLiteral("live"), QVariant::fromValue(&live)}}; }

    /** Color of the ring outside its inner edge, degrees clockwise from the top. */
    static QColor ring(Page &page, double degrees, double distance = 5) {
        const QImage image = page.window.grabWindow();
        const double scale = image.width() / double(page.window.width());
        QQuickItem *core = page["core"]; // the free circle in the middle
        const double radius = core->width() / 2 + distance;
        const QPointF center = core->mapToScene(QPointF(core->width() / 2, core->height() / 2));
        const double angle = qDegreesToRadians(degrees);
        return image.pixelColor(
            ((center + QPointF(qSin(angle) * radius, -qCos(angle) * radius)) * scale).toPoint());
    }
};

TEST_F(MobeatzOrbitTest, ShowsTheValuesOfTheLiveState) {
    fakeelliptical device(false, false, true);
    train(live, device, 400);
    Page page("LiveFrame.qml", properties(), landscape);
    ASSERT_TRUE(page["orbitView"]);
    EXPECT_EQ(live.metric(QStringLiteral("heart"))->text(), page.text("pulse"));
    EXPECT_EQ(live.zoneName(), page.text("zoneName"));
    EXPECT_EQ(QStringLiteral("6:40"), page.text("fieldTime"));
    EXPECT_EQ(live.metric(QStringLiteral("power"))->text(), page.text("field0"));
    EXPECT_EQ(live.metric(QStringLiteral("cadence"))->text(), page.text("field1"));
    EXPECT_EQ(QStringLiteral("14"), page.text("field2"));
    EXPECT_EQ(live.metric(QStringLiteral("efficiency"))->text(), page.text("field3"));
}

TEST_F(MobeatzOrbitTest, ShowsMissingValuesAsMissing) {
    StaticTrainer trainer(qQNaN(), qQNaN(), 60, 7);
    live.update(&trainer);
    Page page("LiveFrame.qml", properties(), portrait);
    ASSERT_TRUE(page["orbitView"]);
    EXPECT_EQ(QStringLiteral("–"), page.text("pulse"));
    EXPECT_EQ(QStringLiteral("kein Puls"), page.text("zoneName"));
    EXPECT_EQ(QStringLiteral("–"), page.text("field0"));
    EXPECT_FALSE(page["heartShape"]->isVisible());
}

// The length of the training is not known: 30 minutes are one round, a longer training takes the round for itself
TEST_F(MobeatzOrbitTest, TheHandNeverJumpsBackAndNeverCompletesTheRound) {
    StaticTrainer trainer(150, 140, 60, 7);
    live.update(&trainer);
    Page page("LiveFrame.qml", properties(), landscape);
    ASSERT_TRUE(page["hand"]);
    double last = 0;
    EXPECT_DOUBLE_EQ(0, page["hand"]->rotation());
    for (int second = 5; second <= 3 * 3600; second += 5) {
        trainer.setSeconds(second);
        live.update(&trainer);
        const double now = page["hand"]->rotation();
        ASSERT_GE(now, last - 1e-9) << second;
        ASSERT_LE(now - last, 1.01) << second;
        ASSERT_LE(now, 345) << second;
        if (second == 900)
            EXPECT_NEAR(180, now, 0.01);
        last = now;
    }
}

TEST_F(MobeatzOrbitTest, TheRingIsFilledUpToTheHandInTheColorOfTheZone) {
    const QColor empty(0x0e, 0x16, 0x14);
    StaticTrainer trainer(200, 100, 60, 7);
    for (int second = 0; second <= 450; second++) { // a quarter
        trainer.setSeconds(second);
        live.update(&trainer);
    }
    {
        Page page("LiveFrame.qml", properties(), landscape);
        ASSERT_TRUE(page["core"]);
        QTest::qWait(100);
        for (const double degrees : {3., 10., 25., 45., 65., 87.}) {
            EXPECT_EQ(QColor("#5fb7a5"), ring(page, degrees)) << degrees;
            EXPECT_EQ(empty, ring(page, degrees, -4)) << degrees;
        }
        EXPECT_EQ(empty, ring(page, 100));
        EXPECT_EQ(empty, ring(page, 315));
    }
    for (int second = 451; second <= 7200; second++) {
        trainer.setSeconds(second);
        live.update(&trainer);
    }
    Page page("LiveFrame.qml", properties(), portrait);
    QTest::qWait(100);
    for (const double degrees : {5., 90., 200., 335.})
        EXPECT_EQ(QColor("#5fb7a5"), ring(page, degrees)) << degrees;
    EXPECT_EQ(empty, ring(page, 351));
}

TEST_F(MobeatzOrbitTest, KeepsItsPartsApart) {
    expectPartsApart({"pulse", "zoneName", "fieldTime", "field0", "field1", "field2", "field3", "controls"});
    expectPartsApart({"orbit", "fieldTime", "field0", "field1", "field2", "field3", "controls"});
}

TEST_F(MobeatzOrbitTest, NothingMovesWhenTheBadgeAppears) {
    expectTheBadgeMovesNothing({"orbit", "fieldTime", "field0", "field1", "field2", "field3"});
}

TEST_F(MobeatzOrbitTest, EveryMetricFitsIntoEveryField) {
    expectEveryMetricFits({"fieldTime", "field0", "field1", "field2", "field3"});
}

TEST_F(MobeatzOrbitTest, TheHeartRestsWhenMotionIsReduced) {
    StaticTrainer trainer(150, 140, 60, 7);
    live.update(&trainer);
    for (const bool reduced : {false, true}) {
        QVariantMap all = properties();
        all.insert(QStringLiteral("reducedMotion"), reduced);
        Page page("LiveFrame.qml", all, landscape);
        ASSERT_TRUE(page["orbitView"] && page["heartBeat"]);
        EXPECT_EQ(!reduced, beats(page));
    }
}

TEST_F(MobeatzOrbitTest, StaysAsFastAfterTwoHoursAsAtTheStart) {
    expectSteadySpeed("orbitView");
}

TEST_F(MobeatzOrbitTest, Screenshots) {
    for (const auto &[name, seconds] : QVector<std::pair<const char *, int>>{
             {"orbit-start", 25}, {"orbit-mitte", 960}, {"orbit-45min", 2700}, {"orbit-2h", 7200}}) {
        LiveState state;
        fakeelliptical device(false, false, true);
        train(state, device, seconds);
        EXPECT_TRUE(shoot(state, name));
    }
    StaticTrainer missing(qQNaN(), qQNaN(), 62, qQNaN());
    live.update(&missing);
    EXPECT_TRUE(shoot(live, "orbit-fehlende-werte"));
}
