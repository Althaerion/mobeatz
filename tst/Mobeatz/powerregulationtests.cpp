#include "powertraining.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numeric>

namespace {

/** Simulated trainings: a person who pedals with this cadence, a little uneven, on a trainer that is late. */
class MobeatzPowerRegulationTest : public PowerTraining {
  protected:
    quint32 seed = 7;
    double sway = 0;
    double exponent = 1; // of the cadence: above 1 the trainer becomes heavier with it
    double unevenness = 1;
    double wanted = 55; // rpm
    double weakAbove = 1e9; // W, above it the person does not reach the wanted cadence
    QVector<double> power; // one a second
    QVector<int> levels;

    MobeatzPowerRegulationTest() { ticks = 1; } // enough for the values, and much faster
    double noise() {
        seed = quint32(quint64(seed) * 16807 % 2147483647);
        return seed / 2147483647.0 - 0.5;
    }
    void train(int seconds) {
        for (int i = 0; i < seconds; i++) {
            sway = sway * 0.7 + noise() * 3 * unevenness;
            double aim = wanted;
            const double needed = powerAt(aim, levelNow());
            if (needed > weakAbove)
                aim *= std::pow(weakAbove / needed, 0.7);
            step += (aim - step) * 0.6; // legs need two seconds for another cadence
            trainer.cadence = step + sway;
            trainer.basis = 0.8 * std::pow(trainer.cadence / 60, exponent - 1);
            trainer.perLevel = 0.15 * std::pow(trainer.cadence / 60, exponent - 1);
            run(1);
            power.append(trainer.power(levelNow()));
            levels.append(int(levelNow()));
        }
    }
    double levelNow() { return trainer.currentResistance().value(); }
    double powerAt(double cadence, double level) const {
        return cadence * std::pow(cadence / 60, exponent - 1) * (0.8 + 0.15 * level);
    }
    void start(int level, double cadence, int target) {
        trainer.press(level);
        step = wanted = cadence;
        control.setTarget(target);
        train(10);
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
        power.clear();
        levels.clear();
    }
    int changes(int from, int to) const {
        int count = 0;
        for (int i = from + 1; i < to; i++)
            count += levels.at(i) != levels.at(i - 1);
        return count;
    }
    /** Changes of direction: up after down and down after up. */
    int turns(int from, int to) const {
        int count = 0, before = 0;
        for (int i = from + 1; i < to; i++) {
            const int way = levels.at(i) - levels.at(i - 1);
            if (way != 0 && before != 0 && (way > 0) != (before > 0))
                count++;
            if (way != 0)
                before = way;
        }
        return count;
    }
    double step = 55;
};

TEST_F(MobeatzPowerRegulationTest, RelievesFastWhenThePersonPedalsFaster) {
    for (const double heavier : {1.0, 1.7}) {
        for (const int delay : {1, 3}) {
            for (const double weak : {1e9, 200.0}) {
                SCOPED_TRACE(testing::Message() << "exponent " << heavier << ", delay " << delay << ", weak above " << weak);
                exponent = heavier;
                trainer.delay = delay;
                weakAbove = weak;
                const int target = qRound(powerAt(55, 14));
                start(14, 55, target);
                train(30);
                EXPECT_LE(changes(0, 30), 1);
                power.clear();
                levels.clear();
                wanted = 85;
                train(90);
                const int first = int(std::find_if(levels.begin(), levels.end(), [](int level) { return level < 14; }) - levels.begin());
                int over = 0;
                for (const double value : power)
                    over += value > target * 1.1;
                const double without = powerAt(85, 14);
                std::cout << "55 to 85 rpm, exponent " << heavier << ", delay " << delay << " s, weak above " << weak << ": target "
                          << target << " W, highest " << qRound(*std::max_element(power.begin(), power.end())) << " W of "
                          << qRound(without) << ", first relief after " << first + 1 << " s, " << over
                          << " s more than 10 % over, level at the end " << levels.last() << std::endl;
                EXPECT_LE(first + 1, 3 + delay);
                EXPECT_LE(over, 10 + 8 * delay);
                for (int i = 1; i < levels.size(); i++)
                    ASSERT_GE(levels.at(i) - levels.at(i - 1), -PowerControl::largestRelief);
                EXPECT_LE(turns(0, 90), 1);
                EXPECT_NEAR(target, std::accumulate(power.end() - 10, power.end(), 0.0) / 10, control.tolerance() + 6);

                // and back: slowly heavier, one level at a time
                levels.clear();
                wanted = 55;
                train(180);
                for (int i = 1; i < levels.size(); i++)
                    ASSERT_LE(levels.at(i) - levels.at(i - 1), 1) << i;
                EXPECT_LE(turns(0, 180), 1);
                EXPECT_NEAR(14, levels.last(), 1);
                control.stop();
            }
        }
    }
}

TEST_F(MobeatzPowerRegulationTest, AShortSpurtDoesNotRelieve) {
    start(14, 60, 174);
    train(30);
    trainer.cadence = 80;
    run(1);
    train(20);
    EXPECT_EQ(14, levels.last());
    EXPECT_EQ(0, changes(0, levels.size()));
}

TEST_F(MobeatzPowerRegulationTest, FollowsWhileTheCadenceStillRises) {
    start(14, 55, qRound(powerAt(55, 14)));
    train(30);
    for (int i = 0; i < 15; i++) {
        wanted += 2;
        train(1);
    }
    train(5);
    EXPECT_LE(levels.last(), 9) << "20 seconds, with one level every 10 it would be 12";
}

// 1.5 is a person who drifts by 5 % for 20 seconds now and then: that is what the window reacts to
TEST_F(MobeatzPowerRegulationTest, HardlyChangesTheLevelWithAnEvenCadence) {
    for (const double uneven : {1.0, 1.5}) {
        for (const double heavier : {1.0, 1.7}) {
            for (const double cadence : {55.0, 62.0, 68.0, 75.0}) {
                SCOPED_TRACE(testing::Message() << "uneven " << uneven << ", exponent " << heavier << ", cadence " << cadence);
                exponent = heavier;
                unevenness = uneven;
                start(10, cadence, 150);
                train(1200);
                std::cout << "even cadence " << cadence << ", uneven " << uneven << ", exponent " << heavier << ": "
                          << changes(120, 1200) << " changes in minutes 3 to 20" << std::endl;
                EXPECT_LE(changes(120, 1200), uneven > 1 ? 15 : 4);
                control.stop();
            }
        }
    }
}

// The song changes every two minutes
TEST_F(MobeatzPowerRegulationTest, HoldsThePowerForHalfAnHourWithoutSwinging) {
    const double cadences[] = {60, 72, 55, 66, 84, 63};
    for (const double heavier : {1.0, 1.7}) {
        for (const double uneven : {1.0, 1.5}) {
            for (const int delay : {1, 4}) {
                SCOPED_TRACE(testing::Message() << "exponent " << heavier << ", uneven " << uneven << ", delay " << delay);
                exponent = heavier;
                unevenness = uneven;
                trainer.delay = delay;
                start(10, 60, 150);
                int settled = 0, inside = 0, most = 0, mostTurns = 0;
                for (int part = 0; part < 15; part++) {
                    wanted = cadences[part % 6];
                    train(120);
                    const int begin = part * 120;
                    most = qMax(most, changes(begin + 60, begin + 120));
                    mostTurns = qMax(mostTurns, turns(begin, begin + 120));
                    for (int i = begin + 80; i < begin + 120; i++) {
                        settled++;
                        inside += qAbs(power.at(i) - 150) <= 15;
                    }
                }
                std::cout << "30 minutes, exponent " << heavier << ", uneven " << uneven << ", delay " << delay << " s: "
                          << changes(0, levels.size()) << " changes, at most " << most << " in the second minute, " << mostTurns
                          << " turns in two minutes, settled " << 100 * inside / settled << " % within 10 %" << std::endl;
                EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
                EXPECT_LE(mostTurns, 1);
                EXPECT_GE(100 * inside / settled, 85);
                control.stop();
            }
        }
    }
}

} // namespace
