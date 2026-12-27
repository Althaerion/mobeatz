#include "Tools/testsettings.h"
#include "devices/fakeelliptical/fakeelliptical.h"

#include <QTest>
#include <gtest/gtest.h>

class MobeatzSimulatorTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzSimulator")};
    MobeatzSimulatorTest() {
        settings.qsettings.clear();
        settings.activate();
    }
    static double power(fakeelliptical &device) { return device.wattsMetric().value(); }
    static double heart(fakeelliptical &device) { return device.currentHeart().value(); }
};

TEST_F(MobeatzSimulatorTest, AlternatesHardAndEasySections) {
    fakeelliptical device(false, false, true);
    device.advance(4 * 60);
    EXPECT_NEAR(110, power(device), 20);
    EXPECT_NEAR(62, device.currentCadence().value(), 6);
    EXPECT_DOUBLE_EQ(6, device.currentResistance().value());
    device.advance(2 * 60 + 40); // 1:40 into the first interval
    EXPECT_NEAR(225, power(device), 25);
    EXPECT_NEAR(78, device.currentCadence().value(), 6);
    EXPECT_DOUBLE_EQ(14, device.currentResistance().value());
}

TEST_F(MobeatzSimulatorTest, LetsThePulseFollowThePowerWithADelay) {
    fakeelliptical device(false, false, true);
    device.advance(5 * 60);
    const double before = heart(device);
    device.advance(10);
    const double rise10s = heart(device) - before;
    device.advance(100);
    const double rise110s = heart(device) - before;
    EXPECT_LT(rise10s, 10);
    EXPECT_GT(rise110s, 25);
    EXPECT_LT(heart(device), 190);
}

TEST_F(MobeatzSimulatorTest, AnswersMoreResistanceWithMorePowerAndPulse) {
    fakeelliptical same(false, false, true), harder(false, false, true);
    same.advance(60);
    harder.advance(60);
    harder.changeResistance(16);
    same.advance(120);
    harder.advance(120);
    EXPECT_DOUBLE_EQ(16, harder.currentResistance().value());
    EXPECT_GT(power(harder), power(same) + 60);
    EXPECT_GT(heart(harder), heart(same) + 10);
}

// The simulator takes a level of the app with its next second. What the person presses after that counts
TEST_F(MobeatzSimulatorTest, TheHandWinsOverAnEarlierLevelOfTheApp) {
    fakeelliptical trainer(false, false, true);
    trainer.setPaused(false);
    trainer.advance(1);
    trainer.changeResistance(9);
    trainer.pressResistance(3);
    trainer.advance(2);
    EXPECT_EQ(3, qRound(trainer.currentResistance().value()));
}

TEST_F(MobeatzSimulatorTest, RunsAtAnyPaceWithTheSameResult) {
    fakeelliptical atOnce(false, false, true), inSteps(false, false, true);
    atOnce.advance(600);
    for (int i = 0; i < 2400; i++)
        inSteps.advance(0.25);
    EXPECT_EQ(QTime(0, 10), atOnce.elapsedTime());
    EXPECT_EQ(QTime(0, 10), inSteps.elapsedTime());
    EXPECT_DOUBLE_EQ(power(atOnce), power(inSteps));
    EXPECT_DOUBLE_EQ(heart(atOnce), heart(inSteps));
    EXPECT_DOUBLE_EQ(atOnce.odometer(), inSteps.odometer());
    EXPECT_GT(atOnce.odometer(), 0.5);
}

TEST_F(MobeatzSimulatorTest, StopsTheClockInAPauseWhileThePulseCalmsDown) {
    fakeelliptical device(false, false, true);
    device.advance(400);
    const double before = heart(device);
    device.setPaused(true);
    device.advance(60);
    EXPECT_EQ(QTime(0, 6, 40), device.elapsedTime());
    EXPECT_DOUBLE_EQ(0, power(device));
    EXPECT_LT(heart(device), before - 10);
    EXPECT_GT(heart(device), 60);
}

TEST_F(MobeatzSimulatorTest, BeginsAgainWithTheNextTraining) {
    fakeelliptical device(false, false, true);
    device.advance(400);
    device.clearStats();
    device.advance(60);
    EXPECT_EQ(QTime(0, 1), device.elapsedTime());
    EXPECT_DOUBLE_EQ(6, device.currentResistance().value());
}

TEST_F(MobeatzSimulatorTest, RunsFasterThanRealTimeWhenAsked) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/simulation_speed"), 20);
    settings.qsettings.sync();
    fakeelliptical device(false, false, true);
    QTest::qWait(1500);
    const int seconds = QTime(0, 0).secsTo(device.elapsedTime());
    EXPECT_GE(seconds, 15);
    EXPECT_LE(seconds, 60);
}
