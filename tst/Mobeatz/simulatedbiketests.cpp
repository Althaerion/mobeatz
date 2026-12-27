#include "Tools/testsettings.h"
#include "resistancecontrol.h"
#include "simulatedbike.h"

#include <QTest>
#include <gtest/gtest.h>

class MobeatzSimulatedBikeTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzSimulatedBike")};
    MobeatzSimulatedBikeTest() {
        settings.qsettings.clear();
        settings.activate();
    }
    static double level(SimulatedBike &bike) { return bike.currentResistance().value(); }
    static double cadence(SimulatedBike &bike) { return bike.currentCadence().value(); }

    // The mean of a minute after the change has settled
    static double power(int level, int rpm) {
        SimulatedBike bike;
        bike.setPerson(rpm, 38);
        bike.pressResistance(level);
        bike.advance(30);
        double sum = 0;
        for (int i = 0; i < 60; i++) {
            bike.advance(1);
            sum += bike.watts();
        }
        return sum / 60;
    }
};

// Two points that an IC6 sent
TEST_F(MobeatzSimulatedBikeTest, NeedsThePowerOfAnIcgBike) {
    EXPECT_NEAR(160, power(31, 91), 8);
    EXPECT_NEAR(216, power(36, 96), 11);
}

TEST_F(MobeatzSimulatedBikeTest, NeedsMorePowerWithEveryLevelAndAFasterCadence) {
    double before = 0;
    for (int level = 0; level <= 100; level += 10) {
        const double now = power(level, 80);
        EXPECT_GT(now, before + (level ? 10 : 0)) << level;
        EXPECT_GT(power(level, 100), now) << level;
        before = now;
    }
    EXPECT_LT(power(0, 80), 30);
}

TEST_F(MobeatzSimulatedBikeTest, RidesAProgramOfAllEffortsByItself) {
    SimulatedBike bike;
    double lowest = 1000, highest = 0;
    for (int second = 0; second < 30 * 60; second++) {
        bike.advance(1);
        EXPECT_GE(level(bike), 0);
        EXPECT_LE(level(bike), 100);
        if (second > 60) {
            EXPECT_GT(cadence(bike), 50);
            EXPECT_LT(cadence(bike), 115);
            lowest = qMin<double>(lowest, bike.watts());
            highest = qMax<double>(highest, bike.watts());
        }
    }
    // Of an FTP of 200 W: white to red
    EXPECT_LT(lowest, 110);
    EXPECT_GT(highest, 212);
    EXPECT_LT(highest, 400);
}

TEST_F(MobeatzSimulatedBikeTest, KeepsTheLevelTurnedByHand) {
    SimulatedBike bike;
    bike.advance(60);
    bike.pressResistance(47);
    bike.advance(1);
    EXPECT_DOUBLE_EQ(47, level(bike));
    bike.advance(900); // the program goes on
    EXPECT_DOUBLE_EQ(47, level(bike));
    bike.pressResistance(130);
    bike.advance(1);
    EXPECT_DOUBLE_EQ(100, level(bike));
    bike.pressResistance(-5);
    bike.advance(1);
    EXPECT_DOUBLE_EQ(0, level(bike));
}

TEST_F(MobeatzSimulatedBikeTest, DoesNotObeyTheApp) {
    SimulatedBike bike;
    bike.pressResistance(40);
    bike.advance(5);
    bike.changeResistance(60);
    bike.changePower(300);
    bike.advance(10);
    EXPECT_DOUBLE_EQ(40, level(bike));

    ResistanceControl control;
    control.update(&bike, 0);
    control.allow(ResistanceControl::Plan);
    EXPECT_FALSE(control.controllable());
    EXPECT_FALSE(control.request(ResistanceControl::Plan, 60));
    bike.advance(10);
    EXPECT_DOUBLE_EQ(40, level(bike));
}

TEST_F(MobeatzSimulatedBikeTest, StopsInAPauseWhileThePulseCalmsDown) {
    SimulatedBike bike;
    bike.advance(400);
    const double heart = bike.currentHeart().value(), distance = bike.odometer();
    EXPECT_GT(heart, 100);
    EXPECT_GT(distance, 1);
    bike.setPaused(true);
    bike.advance(60);
    EXPECT_EQ(QTime(0, 6, 40), bike.elapsedTime());
    EXPECT_EQ(0, bike.watts());
    EXPECT_DOUBLE_EQ(0, cadence(bike));
    EXPECT_DOUBLE_EQ(distance, bike.odometer());
    EXPECT_LT(bike.currentHeart().value(), heart - 10);
}

TEST_F(MobeatzSimulatedBikeTest, BeginsAgainWithTheNextTraining) {
    SimulatedBike first, again;
    first.advance(60);
    again.advance(400);
    again.pressResistance(80);
    again.clearStats();
    again.advance(60);
    EXPECT_EQ(QTime(0, 1), again.elapsedTime());
    EXPECT_DOUBLE_EQ(level(first), level(again));
    EXPECT_EQ(first.watts(), again.watts());
}

TEST_F(MobeatzSimulatedBikeTest, RunsFasterThanRealTimeWhenAsked) {
    QTest::qWait(300); // simulated trainers left over from other tests return to the clock before they get fast too
    settings.qsettings.setValue(QStringLiteral("mobeatz/simulation_speed"), 20);
    settings.qsettings.sync();
    SimulatedBike bike;
    QTest::qWait(1500);
    const int seconds = QTime(0, 0).secsTo(bike.elapsedTime());
    EXPECT_GE(seconds, 15);
    EXPECT_LE(seconds, 60);
}
