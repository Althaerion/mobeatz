#include "devices/fakeelliptical/fakeelliptical.h"
#include "pulsetraining.h"

#include <algorithm>
#include <iostream>

namespace {

/** Whole trainings with the simulated person, whose pulse follows the level with a delay. */
class MobeatzPulseRegulationTest : public PulseTraining {
  protected:
    fakeelliptical simulator{false, false, true};
    QVector<double> heart; // one a second since start()
    QVector<int> levels;

    void second() {
        simulator.advance(1);
        now += 1000;
        tick(&simulator);
    }
    /** Starts at this level and trains on for minutes. */
    void train(int level, int minutes) {
        simulator.clearStats();
        simulator.pressResistance(level);
        for (int i = 0; i < 60; i++)
            second();
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
        heart.clear();
        levels.clear();
        for (int i = 0; i < minutes * 60; i++) {
            second();
            heart.append(simulator.currentHeart().value());
            levels.append(resistance.reported());
        }
    }
    int changes(int from, int to) const {
        int count = 0;
        for (int i = from + 1; i < to; i++)
            count += levels.at(i) != levels.at(i - 1);
        return count;
    }
    /** Levels down at once. */
    int largestDrop() const {
        int largest = 0;
        for (int i = 1; i < levels.size(); i++)
            largest = qMax(largest, levels.at(i - 1) - levels.at(i));
        return largest;
    }
    int longestStill() const {
        int longest = 0, still = 0;
        for (int i = 1; i < heart.size(); i++) {
            still = heart.at(i) == heart.at(i - 1) ? still + 1 : 0;
            longest = qMax(longest, still);
        }
        return longest;
    }
    double highest(int from, int to) const { return *std::max_element(heart.begin() + from, heart.begin() + to); }
    double lowest(int from, int to) const { return *std::min_element(heart.begin() + from, heart.begin() + to); }
};

TEST_F(MobeatzPulseRegulationTest, BringsThePulseToTheTargetAndHoldsItWithoutSwinging) {
    control.setMaximumLevel(20);
    const struct {
        int interval;
        double cadence, delay;
    } persons[] = {{20, 50, 15}, {20, 62, 36}, {20, 85, 120}, {30, 62, 36}, {30, 85, 70}}; // 36 is the simulator as it is
    for (const auto &person : persons) {
        SCOPED_TRACE(testing::Message() << person.interval << " s, cadence " << person.cadence << ", delay " << person.delay);
        control.setInterval(person.interval);
        simulator.setPerson(person.cadence, person.delay);
        train(4, 45);
        EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
        std::cout << person.interval << " s, " << person.cadence << " rpm, delay " << person.delay
                  << " s: pulse from minute 10 " << lowest(600, 2700) << " to " << highest(600, 2700) << ", highest "
                  << highest(0, 2700) << ", changes from minute 10 " << changes(600, 2700) << ", longest without change "
                  << longestStill() << " s, largest drop " << largestDrop() << std::endl;
        EXPECT_LT(highest(0, 2700), 130 + 10) << "overshoot";
        EXPECT_GT(lowest(900, 2700), 130 - 10);
        EXPECT_LE(changes(600, 2700), 8) << "it swings"; // the power of this person sways by 10 W, the level follows a little
        for (int i = 1; i < levels.size(); i++)
            ASSERT_LE(levels.at(i) - levels.at(i - 1), 5) << i; // once it knows person and trainer
        EXPECT_LE(largestDrop(), 2);
        control.stop();
    }
}

// Two minutes fast and two slow for 20 minutes: the control must not make it worse than the same level all the time
TEST_F(MobeatzPulseRegulationTest, DoesNotSwingWithAPersonWhoPedalsInIntervals) {
    control.setMaximumLevel(20);
    train(6, 50);
    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
    const double with = highest(600, 1500) - lowest(600, 1500);
    const int most = *std::max_element(levels.begin(), levels.end());
    std::cout << "changes " << changes(600, 3000) << ", largest drop " << largestDrop() << std::endl;
    EXPECT_LE(largestDrop(), 2);
    EXPECT_LE(changes(600, 3000), 40) << "it follows twenty changes of the cadence, in one or two steps";
    control.stop();

    simulator.clearStats();
    simulator.pressResistance(most);
    heart.clear();
    for (int i = 0; i < 1560; i++) {
        second();
        heart.append(simulator.currentHeart().value());
    }
    const double without = highest(660, 1560) - lowest(660, 1560);
    std::cout << "swing with " << with << ", without " << without << ", highest level " << most << std::endl;
    EXPECT_LT(with, without * 1.3 + 2);
}

TEST_F(MobeatzPulseRegulationTest, StaysBelowTheHighestLevelWhenThatIsNotEnough) {
    control.setMaximumLevel(7);
    simulator.setPerson(50, 36);
    train(5, 20);
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_EQ(7, *std::max_element(levels.begin(), levels.end()));
    EXPECT_EQ(7, levels.last());
    EXPECT_LT(highest(0, 1200), 125);
}

} // namespace
