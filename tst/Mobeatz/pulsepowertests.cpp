#include "pulsepower.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <gtest/gtest.h>

namespace {

const double missing = std::numeric_limits<double>::quiet_NaN();
constexpr int delay = 36;

/** Blocks of 60 to 130 seconds with 90 to 210 W, as irregular as real ones. */
double load(int second) {
    static const int seconds[] = {70, 110, 90, 130, 60, 125, 80};
    static const int watts[] = {100, 200, 140, 210, 120, 180, 90, 160, 130, 190, 110};
    int block = 0;
    for (int end = 0; second >= (end += seconds[block % 7]);)
        block++;
    return watts[block % 11];
}
double pulseAt(double watts) { return 90 + 0.3 * watts; }

/** The pulse belongs exactly to the power 36 seconds before. */
Training training(int seconds, const std::function<double(int)> &power = load) {
    Training training;
    for (int s = 0; s < seconds; s++) {
        training.power.append(power(s));
        training.heart.append(pulseAt(power(qMax(0, s - delay))));
    }
    training.info.seconds = seconds;
    return training;
}

/** How far the points of the band are at most from the pulse that belongs to their power. */
double farthest(const PulsePower &curve) {
    const QVariantMap moved = curve.toVariant()["moved"].toMap();
    const QVariantList watts = moved["watts"].toList(), pulses = moved["pulses"].toList();
    double farthest = watts.isEmpty() ? missing : 0;
    for (int i = 0; i < watts.size(); i++)
        if (!std::isnan(watts.at(i).toDouble()))
            farthest = qMax(farthest, qAbs(pulses.at(i).toDouble() - pulseAt(watts.at(i).toDouble())));
    return farthest;
}

} // namespace

TEST(MobeatzPulsePowerTest, FindsHowMuchLaterThePulseFollows) {
    const PulsePower curve(training(2400));
    EXPECT_EQ(PulsePower::None, curve.doubt());
    EXPECT_DOUBLE_EQ(delay, curve.delay());
    EXPECT_LT(farthest(curve), 1e-6);
}

TEST(MobeatzPulsePowerTest, FindsTheDelayDespiteASlowClimbOfThePulse) {
    Training climbing = training(3600);
    for (int s = 0; s < 3600; s++)
        climbing.heart[s] += s / 120.0; // 30 bpm in the hour
    EXPECT_NEAR(delay, PulsePower(climbing).delay(), 1);
}

TEST(MobeatzPulsePowerTest, IsNotMisledByDropoutsOfThePulse) {
    Training gaps = training(2400);
    for (int s = 400; s < 2400; s++)
        if (s % 7 == 0 || s % 400 < 45)
            gaps.heart[s] = missing;
    const PulsePower curve(gaps);
    EXPECT_NEAR(delay, curve.delay(), 1);
    EXPECT_LT(farthest(curve), 1e-6); // power and pulse are averaged over the same seconds
    EXPECT_NEAR(pulseAt(150), curve.byPower().at(150), 1);
    EXPECT_NEAR(PulsePower(training(2400)).drop(), curve.drop(), 1);
}

TEST(MobeatzPulsePowerTest, TakesNoValueAcrossAPause) {
    Training paused = training(3600);
    // Cut out as a pause does, 90 of every 400 seconds, the last one first
    for (int second = 2900; second > 0; second -= 400) {
        paused.power.remove(second, 90);
        paused.heart.remove(second, 90);
        paused.info.pauses.prepend({second, 90});
    }
    for (int i = 0; i < paused.info.pauses.size(); i++)
        paused.info.pauses[i].second -= 90 * i; // without the pauses before it
    paused.info.seconds = paused.power.size();
    const PulsePower curve(paused);
    EXPECT_NEAR(delay, curve.delay(), 1);
    EXPECT_LT(farthest(curve), 1);
    paused.info.pauses.clear();
    EXPECT_GT(farthest(PulsePower(paused)), 5) << "the pauses make no difference here, this test proves nothing";
}

TEST(MobeatzPulsePowerTest, SaysWhyThereIsNoDelay) {
    EXPECT_EQ(PulsePower::TooShort, PulsePower(training(1199)).doubt());
    EXPECT_TRUE(std::isnan(PulsePower(training(1199)).delay()));
    EXPECT_EQ(PulsePower::None, PulsePower(training(1200)).doubt());

    EXPECT_EQ(PulsePower::TooSteady, PulsePower(training(2400, [](int s) { return 150 + (load(s) - 150) / 20; })).doubt());

    Training other = training(2400);
    for (int s = 0; s < 2400; s++)
        other.heart[s] = 130 + 10 * std::sin(s / 41.0);
    EXPECT_EQ(PulsePower::Unclear, PulsePower(other).doubt());
    // The same every minute: 36 seconds later is as good as 96
    EXPECT_EQ(PulsePower::Unclear, PulsePower(training(2400, [](int s) { return s % 60 < 30 ? 100 : 200; })).doubt());

    Training without = training(2400);
    without.heart.fill(missing);
    EXPECT_EQ(PulsePower::NoValues, PulsePower(without).doubt());
    EXPECT_TRUE(PulsePower(without).toVariant().isEmpty());
    EXPECT_TRUE(PulsePower(Training()).toVariant().isEmpty());
}

TEST(MobeatzPulsePowerTest, TakesTheUsualDelayWithoutOneOfItsOwn) {
    const QVariantMap curve = PulsePower(training(1000)).toVariant();
    EXPECT_TRUE(std::isnan(curve["delay"].toDouble()));
    EXPECT_EQ(40, curve["usedDelay"].toInt());
    EXPECT_FALSE(curve["band"].toList().isEmpty());
}

TEST(MobeatzPulsePowerTest, ComparesTheEfficiencyOfBothHalves) {
    // 150 W all the time, 120 bpm in the first half after warming up, 125 in the second, 60 while warming up
    Training steady = training(2700, [](int) { return 150; });
    for (int s = 0; s < 2700; s++)
        steady.heart[s] = s < 300 ? 60 : s < 1500 ? 120 : 125;
    EXPECT_NEAR(4, PulsePower(steady).drop(), 0.15); // 1 - 120 / 125
    for (int s = 1500; s < 2700; s++)
        steady.heart[s] = 100;
    EXPECT_NEAR(-20, PulsePower(steady).drop(), 0.8); // it can get better
    for (int s = 1500; s < 2150; s++)
        steady.heart[s] = missing;
    EXPECT_TRUE(std::isnan(PulsePower(steady).drop()));
    EXPECT_TRUE(std::isnan(PulsePower(training(1199)).drop()));
}

TEST(MobeatzPulsePowerTest, TellsThePulseAtAPowerOnlyWhereItWasReached) {
    // Rises slowly from 100 W to 160 W, 30 seconds for each W
    const PulseByPower rising = PulsePower(training(1800, [](int s) { return 100 + s / 30; })).byPower();
    EXPECT_NEAR(pulseAt(150), rising.at(150), 0.5);
    EXPECT_TRUE(std::isnan(rising.at(180)));
    // 145 W are within 10 W, but 150 were never reached
    EXPECT_TRUE(std::isnan(PulsePower(training(1800, [](int) { return 145; })).byPower().at(150)));
    PulseByPower few;
    few.pulses = {{149, {60, 60 * 130}}, {151, {59, 59 * 130}}};
    EXPECT_TRUE(std::isnan(few.at(150)));
    few.pulses[151] = {60, 60 * 140};
    EXPECT_DOUBLE_EQ(135, few.at(150));
}

TEST(MobeatzPulsePowerTest, GivesTheSameForACorrectedTraining) {
    Training corrected = training(2400);
    PulseByPower stored = PulsePower(corrected).byPower();
    for (double &watts : corrected.power)
        watts *= 1.2;
    corrected.info.powerFactor = 1.2;
    const PulsePower curve(corrected);
    EXPECT_DOUBLE_EQ(delay, curve.delay());
    stored.factor = 1.2;
    EXPECT_NEAR(stored.at(150), curve.byPower().at(150), 1e-6); // what is stored needs no new calculation
    EXPECT_NEAR(pulseAt(125), curve.byPower().at(150), 1);
}

TEST(MobeatzPulsePowerTest, LeavesOutSecondsWithoutPedaling) {
    const PulsePower curve(training(2400, [](int s) { return s >= 1200 && s < 1300 ? 0 : load(s); }));
    for (const char *name : {"moved", "loops"})
        for (const QVariant &watts : curve.toVariant()[name].toMap()["watts"].toList())
            EXPECT_FALSE(watts.toDouble() < 80) << name;
}

TEST(MobeatzPulsePowerTest, DrawsABandAndFewPoints) {
    const QVariantMap curve = PulsePower(training(7200)).toVariant();
    const QVariantMap loops = curve["loops"].toMap();
    EXPECT_LE(loops["watts"].toList().size(), 400);
    ASSERT_GT(loops["watts"].toList().size(), 200);
    EXPECT_EQ(loops["watts"].toList().size(), loops["pulses"].toList().size());
    EXPECT_FALSE(std::isnan(loops["watts"].toList().at(1).toDouble())); // from the start on
    EXPECT_TRUE(std::isnan(curve["moved"].toMap()["watts"].toList().at(1).toDouble())); // without warming up
    const QVariantList band = curve["band"].toList();
    ASSERT_GT(band.size(), 10);
    EXPECT_LE(band.size(), 60);
    for (const QVariant &one : band) {
        const QVariantMap at = one.toMap();
        EXPECT_NEAR(pulseAt(at["watts"].toDouble()), at["middle"].toDouble(), 1.5);
        EXPECT_LE(at["low"].toDouble(), at["middle"].toDouble());
        EXPECT_GE(at["high"].toDouble(), at["middle"].toDouble());
    }
}
