#include "pulsetraining.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <QBluetoothDeviceInfo>

namespace {

/** One simulated person on one simulated trainer. All of them have 130 bpm at 143 W. */
struct Ride {
    const char *name;
    QVector<double> cadences; // rpm, one after the other
    int seconds = 240;        // each of them
    double gain = 0.42;       // bpm per W
    int dead = 10;            // s until the pulse begins to follow the power,
    double lag = 28;          // and the time constant with which it does
    double exponent = 1;      // of the cadence in the power: above 1 the trainer becomes heavier with it
    double perLevel = 0.15;   // W per rpm and level
    int trainerDelay = 1;     // s
    double drift = 0;         // bpm a minute, the pulse rises at the same power
};

const QVector<double> music{62, 78, 55, 70, 85, 60};
const Ride rides[] = {
    {"even 62 rpm", {62}},
    {"even 85 rpm", {85}},
    {"quick pulse (15 s)", {55}, 240, 0.42, 0, 15},
    {"slow pulse (75 s)", {62}, 240, 0.42, 15, 60},
    {"very slow pulse (120 s)", {70}, 240, 0.42, 20, 100},
    {"strong answer of the pulse", {62}, 240, 0.8},
    {"weak answer of the pulse", {62}, 240, 0.25},
    {"pulse drifts by 13 bpm", {62}, 240, 0.42, 10, 28, 1, 0.15, 1, 0.3},
    {"trainer with coarse levels", {62}, 240, 0.42, 10, 28, 1, 0.35},
    {"music, every 4 min", music, 240},
    {"music, W ~ rpm^1.7", music, 240, 0.42, 10, 28, 1.7},
    {"music, trainer 4 s late", music, 240, 0.42, 10, 28, 1, 0.15, 4},
    {"music, slow pulse", music, 240, 0.42, 15, 60},
    {"music, strong answer", music, 240, 0.8, 10, 28, 1.7},
    {"music, every 2 min", music, 120, 0.42, 10, 28, 1.7},
    {"55 and 85 rpm, every 5 min", {55, 85}, 300, 0.42, 10, 28, 1.7},
};

class MobeatzPulseSimulation : public PulseTraining {
  protected:
    static constexpr int target = 130, minutes = 45;
    quint32 seed = 7;
    QVector<double> heart, watts; // one a second since start()
    QVector<int> levels;

    double noise() {
        seed = quint32(quint64(seed) * 16807 % 2147483647);
        return seed / 2147483647.0 - 0.5;
    }
    double levelNow() { return trainer.currentResistance().value(); }

    // The state of the person
    double sway = 0, legs = 0, pulse = 0;
    QVector<double> waiting; // the power whose effect is still to come
    int clock = 0;

    void ride(const Ride &ride, int seconds, bool moves) {
        const double basis = 0.8 + 6 * (0.15 - ride.perLevel); // level 6 is the same on every trainer
        for (int i = 0; i < seconds; i++, clock++) {
            const double wanted = moves ? ride.cadences.at(i / ride.seconds % ride.cadences.size()) : ride.cadences.first();
            sway = sway * 0.7 + noise() * 3;
            legs = legs == 0 ? wanted : legs + (wanted - legs) * 0.6;
            const double cadence = legs + sway;
            const double power = cadence * std::pow(cadence / 62, ride.exponent - 1) * qMax(0.2, basis + ride.perLevel * levelNow());
            waiting.append(power);
            const double felt = waiting.size() > ride.dead ? waiting.takeFirst() : waiting.first();
            const double goal = target + ride.gain * (felt - 143) + (moves ? ride.drift * i / 60 : 0);
            pulse = pulse == 0 ? goal : pulse + (goal - pulse) / ride.lag;
            trainer.second();
            trainer.setCadence(cadence);
            trainer.setWatts(power);
            trainer.setHeart(qRound(pulse + 0.8 * std::sin(clock / 7.0) + noise()));
            now += 1000;
            tick();
            heart.append(pulse);
            watts.append(power);
            levels.append(int(levelNow()));
        }
    }
    void begin(const Ride &ride, int level) {
        sway = legs = pulse = 0;
        waiting.clear();
        clock = 0;
        trainer.delay = ride.trainerDelay;
        trainer.press(level);
        this->ride(ride, 120, false);
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
        heart.clear();
        watts.clear();
        levels.clear();
    }

    struct Result {
        int settled = -1; // s until the pulse is within 5 bpm and stays there for a minute
        double most = 0;  // bpm over the target
        int over5 = 0, over10 = 0; // s
        int inside = 0;   // % within 5 bpm from minute 10
        double lowest = 999, highest = 0; // from minute 10
        int changes = 0, turns = 0;       // turns: up after down and down after up, the most in ten minutes
        double peak = 0;  // W, mean of 5 s
    };
    Result result() const {
        Result result;
        int inRow = 0, before = 0, late = 0;
        QVector<int> turnsAt;
        for (int i = 0; i < heart.size(); i++) {
            const double off = heart.at(i) - target;
            inRow = qAbs(off) <= 5 ? inRow + 1 : 0;
            if (inRow == 60 && result.settled < 0)
                result.settled = i - 59;
            result.most = qMax(result.most, off);
            result.over5 += off > 5;
            result.over10 += off > 10;
            if (i >= 600) {
                late++;
                result.inside += qAbs(off) <= 5;
                result.lowest = qMin(result.lowest, heart.at(i));
                result.highest = qMax(result.highest, heart.at(i));
            }
            const int way = i > 0 ? levels.at(i) - levels.at(i - 1) : 0;
            result.changes += way != 0;
            if (way != 0 && before != 0 && (way > 0) != (before > 0))
                turnsAt.append(i);
            if (way != 0)
                before = way;
            if (i >= 4)
                result.peak = qMax(result.peak, (watts.at(i) + watts.at(i - 1) + watts.at(i - 2) + watts.at(i - 3) + watts.at(i - 4)) / 5);
        }
        for (int i = 0; i < turnsAt.size(); i++)
            result.turns = qMax(result.turns, int(std::count_if(turnsAt.begin() + i, turnsAt.end(), [&](int at) { return at < turnsAt.at(i) + 600; })));
        result.inside = 100 * result.inside / qMax(1, late);
        return result;
    }
};

TEST_F(MobeatzPulseSimulation, ComparesTheRides) {
    control.setTarget(target);
    control.setMaximumLevel(25);
    int number = 0;
    std::cout << "TABLE ride | until in the window | most over | s over 5 | s over 10 | % inside | lowest to highest | changes | turns | W" << std::endl;
    for (const int interval : {30, 20}) {
        control.setInterval(interval);
        for (const Ride &one : rides) {
            trainer.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothUuid(), QStringLiteral("TEST%1").arg(++number), 0);
            for (const char *training : {"first ", "second"}) {
                begin(one, 5);
                ride(one, minutes * 60, true);
                const Result r = result();
                std::cout << "TABLE " << interval << " s, " << training << ", " << std::setw(28) << std::left << one.name << " | " << r.settled << " | " << std::fixed << std::setprecision(1)
                          << r.most << " | " << r.over5 << " | " << r.over10 << " | " << r.inside << " | " << r.lowest << " to "
                          << r.highest << " | " << r.changes << " | " << r.turns << " | " << qRound(r.peak) << std::endl;
                EXPECT_EQ(Control::Active, control.state()) << one.name << ": " << qPrintable(control.lastText());
                control.stop();
            }
        }
    }
}

} // namespace
