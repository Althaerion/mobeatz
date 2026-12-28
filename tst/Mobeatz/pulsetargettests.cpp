#include "body.h"
#include "levelguide.h"
#include "studioperson.h"

#include <QBluetoothDeviceInfo>
#include <cmath>
#include <iomanip>
#include <iostream>

namespace {

const Body bodies[] = {
    {"usual", 320, 20, 10, 25, 40, 8},          // 0.35 bpm per W
    {"quick pulse", 320, 20, 3, 12, 18, 8},     //
    {"slow pulse", 320, 20, 20, 70, 100, 8},    //
    {"pulse by the legs", 380, 50, 10, 25, 40, 8}, // from 88 to 145 rpm like 90 W more
    {"strong answer", 220, 15, 10, 25, 40, 8},  //
    {"weak answer", 480, 25, 10, 25, 40, 8},    //
    {"tires", 320, 20, 10, 25, 40, 22},         //
};

struct Cadence {
    const char *name;
    int songs; // s, 0: always 100 rpm
};
const Cadence cadences[] = {{"even", 0}, {"4 min", 240}, {"2 min", 120}};

/** What the app knows when the training begins. */
enum Knowledge { Nothing, Knows, Sees15More, Sees15Less };
const char *knowledges[] = {"nothing", "known", "15 % more", "15 % less"};

/** From a pulse of about 120, long settled, to a target of 145, and 30 minutes there. */
class MobeatzPulseTargetTest : public PulseTraining {
  protected:
    static constexpr int target = 145, start = 120;
    struct Result {
        int reached = -1;        // s until it is within 5 bpm for the first time
        int inside = 0;          // % of the 30 minutes within 5 bpm
        double most = 0;         // bpm over the target
        int over10 = 0;          // s
        int told = 0;            // sentences while guiding, else changes of the level
        int moves = 0;           // changes up until it is there
    };
    double exponent = 1;    // of the cadence in the power
    double share = 1;       // of the W the trainer gives usually
    bool obeys = true;
    int oddOnes = 15;       // %
    int number = 30000;
    QVector<double> pulses; // one a second

    double powerOf(double cadence, double level) const {
        return share * cadence * std::pow(cadence / 100, exponent - 1) * (0.3 + 0.12 * level);
    }
    void second(Heart &heart, Person &person, double cadence) {
        const double power = powerOf(cadence, trainer.currentResistance().value());
        const double pulse = heart.second(power, cadence);
        trainer.second();
        trainer.setCadence(cadence);
        trainer.setWatts(power * (1 + 0.04 * person.noise()));
        trainer.setHeart(qRound(pulse + 0.8 * std::sin(trainer.clock / 7.0) + person.noise()));
        now += 1000;
        tick();
        pulses.append(pulse);
    }
    /** Another training before, by hand: some levels, half an hour. */
    void learn(const Body &body, const Cadence &cadence) {
        const Habits habits{"", qMax(1, cadence.songs), 3, true, 0};
        Person person(trainer, habits);
        Heart heart(body);
        const int levels[] = {5, 9, 7, 11, 6, 8, 12, 4};
        for (int i = 0; i < 1920; i++) {
            trainer.press(levels[i / 240 % 8]);
            second(heart, person, cadence.songs ? person.cadence(i) : 100 + 3 * person.noise());
        }
        control.setLearned(PulseModel(control.model()));
    }
    Result ride(const Body &body, const Cadence &cadence, bool guided, Knowledge knowledge) {
        trainer.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothUuid(), QStringLiteral("TEST%1").arg(++number), 0);
        trainer.takesLevels = !guided;
        trainer.sends = PulseTrainer::None;
        share = 1;
        control.setLearned(PulseModel());
        control.trainingStarted();
        if (knowledge != Nothing) {
            Body before = body;
            before.capacity *= knowledge == Sees15More ? 1.15 : knowledge == Sees15Less ? 0.85 : 1;
            share = knowledge == Sees15More ? 1.15 : knowledge == Sees15Less ? 0.85 : 1;
            learn(before, cadence);
            share = 1;
        }
        control.trainingStarted();
        now += 60000;

        const Habits habits{"", qMax(1, cadence.songs), 3, obeys, oddOnes};
        Person person(trainer, habits);
        Heart heart(body);
        LevelGuide guide;
        Result result;
        int at = -1;
        QObject::connect(&guide, &LevelGuide::due, [&](int, int to) {
            result.told++;
            person.told(to);
        });
        const double first = cadence.songs ? 88 : 100;
        int level = 1;
        while (level < 25 && powerOf(first, level + 1) <= body.powerFor(start, first))
            level++;
        trainer.press(level);
        for (int i = 0; i < 480; i++)
            second(heart, person, first + 3 * person.noise());
        pulses.clear();
        EXPECT_TRUE(control.start()) << qPrintable(control.refusal());
        sent();
        int before = level;
        for (at = 0; at < studioMinutes * 60; at++) {
            if (guided)
                person.second();
            second(heart, person, cadence.songs ? person.cadence(at) : 100 + 3 * person.noise());
            guide.update(resistance, now, control.urgent(), power.pace());
            if (control.state() != Control::Active) {
                ADD_FAILURE() << at << " s: " << qPrintable(control.lastText());
                break;
            }
            const int level = qRound(trainer.currentResistance().value());
            if (level != before && !guided)
                result.told++;
            if (level > before && result.reached < 0)
                result.moves++;
            before = level;
            const double off = pulses.constLast() - target;
            if (off >= -5 && result.reached < 0)
                result.reached = at;
            result.inside += qAbs(off) <= 5;
            result.most = qMax(result.most, off);
            result.over10 += off > 10;
        }
        result.inside = 100 * result.inside / (studioMinutes * 60);
        if (guided)
            EXPECT_TRUE(sent().isEmpty()) << "no command, not even one";
        control.stop();
        std::cout << "RIDE|" << (!obeys ? "ignores" : guided ? "guided" : "sets") << "|" << body.name << "|" << cadence.name << "|" << knowledges[knowledge]
                  << "|" << exponent << "|" << result.reached << "|" << result.inside << "|" << std::fixed << std::setprecision(1)
                  << result.most << std::defaultfloat << "|" << result.over10 << "|" << result.told << "|" << result.moves << std::endl;
        return result;
    }
    MobeatzPulseTargetTest() {
        control.setTarget(target);
        control.setMaximumLevel(25);
        settings.qsettings.setValue(HeartZones::maximumKey, 185);
    }
};

class MobeatzPulseTargetPersonTest : public MobeatzPulseTargetTest,
                                     public testing::WithParamInterface<std::tuple<Body, bool>> {};

// The target is never to be more than 10 bpm away. That holds with an even cadence. When a song brings 40 rpm more at once
// she has up to three times the power until the level is lower: 10 s with a trainer that takes levels. With one that she
// sets herself she is told after about 6 s, when her pace has settled, needs 5 to 15 s and often stops one level beside:
// up to 96 s and 20 bpm in half an hour, 162 s and 28 bpm when the power goes with the cadence to the 1.7
TEST_P(MobeatzPulseTargetPersonTest, ReachesTheTargetSoonAndStaysBelowTheLimit) {
    const auto &[body, guided] = GetParam();
    const auto check = [this, guided = guided](const Cadence &cadence, const Result &result) {
        EXPECT_GE(result.reached, 0);
        EXPECT_LE(result.reached, 390);
        EXPECT_LE(result.over10, cadence.songs == 0 ? 0 : !guided ? 15 : exponent > 1 ? 170 : 100);
        EXPECT_LE(result.most, cadence.songs == 0 ? 7 : !guided ? 13 : exponent > 1 ? 28 : 21);
        EXPECT_GE(result.inside, cadence.songs == 0 ? 80 : guided ? 35 : 60);
        EXPECT_LE(result.told, cadence.songs == 0 ? 10 : 45); // in half an hour
        if (cadence.songs == 0 || !guided)
            EXPECT_LE(result.moves, 7); // with a new song or two on the way, 4 to 5 for a person it knows
    };
    for (const Cadence &cadence : cadences) {
        for (const Knowledge knowledge : {Nothing, Knows, Sees15More, Sees15Less}) {
            SCOPED_TRACE(testing::Message() << body.name << ", " << cadence.name << ", " << knowledges[knowledge]);
            check(cadence, ride(body, cadence, guided, knowledge));
        }
    }
    exponent = 1.7;
    check(cadences[1], ride(body, cadences[1], guided, Knows));
}
INSTANTIATE_TEST_SUITE_P(Persons, MobeatzPulseTargetPersonTest,
                         testing::Combine(testing::ValuesIn(bodies), testing::Bool()));

// The app has said "tiefer", and nothing happens. Only the person could do something
TEST_F(MobeatzPulseTargetTest, APersonWhoNeverSetsTheLevelIsToldButNotStopped) {
    obeys = false;
    for (const Body &body : bodies) {
        const Result result = ride(body, cadences[1], true, Knows);
        EXPECT_GE(result.told, 10) << body.name; // up to 21 bpm and 444 s too much, but she hears of it
        EXPECT_LE(result.told, 45) << body.name;
    }
}

} // namespace
