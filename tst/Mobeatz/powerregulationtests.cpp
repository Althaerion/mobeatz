#include "powertraining.h"

#include <algorithm>
#include <cmath>
#include <QBluetoothDeviceInfo>
#include <iostream>
#include <numeric>

namespace {

/** Simulated trainings: a person who pedals with this cadence, a little uneven, on a trainer that is late. */
class MobeatzPowerRegulationTest : public PowerTraining {
  protected:
    quint32 seed = 7;
    double sway = 0;
    double exponent = 1; // of the cadence: above 1 the trainer becomes heavier with it
    double strength = 1; // other than in the training before, the trainer gives so much more or less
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
            trainer.basis = strength * 0.8 * std::pow(trainer.cadence / 60, exponent - 1);
            trainer.perLevel = strength * 0.15 * std::pow(trainer.cadence / 60, exponent - 1);
            run(1);
            power.append(trainer.power(levelNow()));
            levels.append(int(levelNow()));
        }
    }
    double levelNow() { return trainer.currentResistance().value(); }
    double powerAt(double cadence, double level) const {
        return cadence * strength * std::pow(cadence / 60, exponent - 1) * (0.8 + 0.15 * level);
    }
    /** One that the model has never seen: it knows trainers by their name. */
    void anotherTrainer() {
        static int number = 10000;
        trainer.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothUuid(), QStringLiteral("TEST%1").arg(++number), 0);
    }
    /** An earlier training: some levels and cadences, two minutes each, not all of those that come. */
    void rideBefore() {
        for (const int level : {4, 7, 10, 13, 15}) {
            for (const double cadence : {58.0, 70.0, 82.0}) {
                trainer.press(level);
                wanted = cadence;
                train(120);
            }
        }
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
    /** Seconds until the mean of 5 is in the window and stays there for 10. */
    int settledAfter(int target) const {
        int inside = 0;
        for (int i = 4; i < power.size(); i++) {
            const double mean = std::accumulate(power.begin() + i - 4, power.begin() + i + 1, 0.0) / 5;
            inside = qAbs(mean - target) <= control.tolerance() ? inside + 1 : 0;
            if (inside == 10)
                return i - 8;
        }
        return -1;
    }
    double step = 55;
};

// From 55 to 85 rpm and back. The person may be too weak for the new cadence, the trainer may be late
TEST_F(MobeatzPowerRegulationTest, RelievesFastWhenThePersonPedalsFaster) {
    std::cout << "55 to 85 rpm | highest W over the target | s more than 10 % over | s until in the window | and back | changes\n";
    for (const bool known : {false, true}) {
        for (const double heavier : {1.0, 1.7}) {
            for (const int delay : {1, 3}) {
                for (const double weak : {1e9, 200.0}) {
                    SCOPED_TRACE(testing::Message() << "known " << known << ", exponent " << heavier << ", delay " << delay
                                                    << ", weak above " << weak);
                    exponent = heavier;
                    trainer.delay = delay;
                    weakAbove = 1e9;
                    anotherTrainer();
                    if (known)
                        rideBefore();
                    weakAbove = weak;
                    const int target = qRound(powerAt(55, 14));
                    start(14, 55, target);
                    train(30);
                    EXPECT_LE(changes(0, 30), 1);
                    power.clear();
                    levels.clear();
                    wanted = 85;
                    train(120);
                    const int first = int(std::find_if(levels.begin(), levels.end(), [](int level) { return level < 14; }) - levels.begin());
                    int over = 0;
                    for (const double value : power)
                        over += value > target * 1.1;
                    const double most = *std::max_element(power.begin(), power.end()) - target;
                    const int there = settledAfter(target);
                    const int down = changes(0, 120);
                    EXPECT_LE(first + 1, 3 + delay);
                    EXPECT_LE(over, known ? 6 + 4 * delay : 10 + 8 * delay);
                    for (int i = 1; i < levels.size(); i++)
                        ASSERT_GE(levels.at(i) - levels.at(i - 1), -(known ? PowerControl::largestRelief : 4));
                    EXPECT_LE(turns(0, 120), 2);
                    EXPECT_NEAR(target, std::accumulate(power.end() - 10, power.end(), 0.0) / 10, control.tolerance() + 6);

                    // and back: slowly heavier
                    power.clear();
                    levels.clear();
                    wanted = 55;
                    train(180);
                    std::cout << (known ? "known  " : "unknown") << ", W ~ rpm^" << heavier << ", trainer " << delay << " s late, "
                              << (weak < 1000 ? "weak  " : "strong") << " | " << qRound(most) << " | " << over << " | " << there
                              << " | " << settledAfter(target) << " | " << down << " + " << changes(0, 180) << std::endl;
                    for (int i = 1; i < 8; i++)
                        ASSERT_LE(levels.at(i), levels.at(i - 1)) << "before the cadence is steady";
                    // However far it goes at once, never past the level for the target
                    EXPECT_LE(*std::max_element(levels.begin(), levels.end()), 15);
                    EXPECT_LE(turns(0, 180), 1);
                    EXPECT_NEAR(14, levels.last(), 1);
                    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
                    control.stop();
                }
            }
        }
    }
}

// The person wants other watts, ten levels away. In an earlier training the trainer may have given more or less than now
TEST_F(MobeatzPowerRegulationTest, GoesToTheLevelForAnotherTarget) {
    std::cout << "10 levels at 68 rpm | s until in the window | W beyond the target | changes" << std::endl;
    for (const double heavier : {1.0, 1.7}) {
        for (const double weak : {1e9, 200.0}) {
            for (const double today : {1.0, 1.15}) {
                for (const bool up : {true, false}) {
                    SCOPED_TRACE(testing::Message() << "exponent " << heavier << ", weak above " << weak
                                                    << ", gives " << today << ", up " << up);
                    exponent = heavier;
                    trainer.delay = 3;
                    weakAbove = 1e9;
                    strength = 1;
                    anotherTrainer();
                    rideBefore();
                    weakAbove = weak;
                    strength = today;
                    const int from = up ? 5 : 15, to = up ? 15 : 5;
                    start(from, 68, qRound(powerAt(68, from)));
                    train(30);
                    const int target = qRound(qMin(weak * 0.95, powerAt(68, to)));
                    control.setTarget(target);
                    power.clear();
                    levels.clear();
                    train(120);
                    const double beyond = up ? *std::max_element(power.begin(), power.end()) - target
                                             : target - *std::min_element(power.begin(), power.end());
                    const int there = settledAfter(target);
                    EXPECT_GE(there, 0);
                    // Who is too weak pedals faster with every level less, and needs another level then
                    EXPECT_LE(changes(0, 120), weak < 1000 ? 6 : 2);
                    EXPECT_LE(turns(0, 120), weak < 1000 ? 2 : 1);
                    if (weak > 1000 && today == 1.0) {
                        EXPECT_EQ(1, changes(0, 120));
                        EXPECT_LE(there, 10);
                    }
                    std::cout << (up ? "up  " : "down") << ", W ~ rpm^" << heavier << ", "
                              << (weak < 1000 ? "weak  " : "strong") << ", gives " << qRound(100 * today) << " % | "
                              << there << " | " << qRound(beyond) << " | " << changes(0, 120) << std::endl;
                    control.stop();
                }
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

// 1.5 is a person who is 3 rpm off for 5 to 8 seconds now and then
TEST_F(MobeatzPowerRegulationTest, HardlyChangesTheLevelWithAnEvenCadence) {
    for (const bool known : {false, true}) {
        for (const double uneven : {1.0, 1.5}) {
            for (const double heavier : {1.0, 1.7}) {
                for (const double cadence : {55.0, 62.0, 68.0, 75.0}) {
                    SCOPED_TRACE(testing::Message() << "known " << known << ", uneven " << uneven << ", exponent " << heavier
                                                    << ", cadence " << cadence);
                    exponent = heavier;
                    unevenness = 1;
                    anotherTrainer();
                    if (known)
                        rideBefore();
                    unevenness = uneven;
                    start(10, cadence, 150);
                    train(1200);
                    std::cout << (known ? "known" : "unknown") << ", even cadence " << cadence << ", uneven " << uneven
                              << ", W ~ rpm^" << heavier << ": " << changes(120, 1200) << " changes in minutes 3 to 20" << std::endl;
                    EXPECT_LE(changes(120, 1200), uneven > 1 ? 15 : 4);
                    control.stop();
                }
            }
        }
    }
}

// The song changes every two minutes
TEST_F(MobeatzPowerRegulationTest, HoldsThePowerFor45MinutesWithoutSwinging) {
    const double cadences[] = {60, 72, 55, 66, 84, 63, 85};
    constexpr int parts = 22;
    for (const double heavier : {1.0, 1.7}) {
        for (const double uneven : {1.0, 1.5}) {
            for (const int delay : {1, 4}) {
                SCOPED_TRACE(testing::Message() << "exponent " << heavier << ", uneven " << uneven << ", delay " << delay);
                exponent = heavier;
                unevenness = uneven;
                trainer.delay = delay;
                anotherTrainer();
                for (const char *training : {"first", "second"}) {
                    start(10, 60, 150);
                    int settled = 0, inside = 0, mostTurns = 0, until = 0;
                    for (int part = 0; part < parts; part++) {
                        wanted = cadences[part % 7];
                        train(120);
                        const int begin = part * 120;
                        mostTurns = qMax(mostTurns, turns(begin, begin + 120));
                        bool there = false;
                        for (int i = begin; i < begin + 120; i++) {
                            const bool fits = qAbs(power.at(i) - 150) <= 15;
                            there = there || (fits && i > begin + 3);
                            until += !there;
                            if (i >= begin + 40) {
                                settled++;
                                inside += fits;
                            }
                        }
                    }
                    train(60);
                    std::cout << "45 minutes, " << training << " training, W ~ rpm^" << heavier << ", uneven " << uneven
                              << ", trainer " << delay << " s late: " << changes(0, levels.size()) << " changes for " << parts - 1
                              << " changes of the cadence, at most " << mostTurns << " turns in two minutes, " << until / parts
                              << " s until within 10 %, there " << 100 * inside / settled << " % after 40 s" << std::endl;
                    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
                    EXPECT_LE(mostTurns, 2);
                    EXPECT_GE(100 * inside / settled, 80);
                    control.stop();
                }
            }
        }
    }
}

} // namespace
