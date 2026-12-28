#include "levelguide.h"
#include "powertraining.h"
#include "studioperson.h"

#include <cmath>
#include <iostream>

namespace {

constexpr int minutes = studioMinutes;

const Habits habits[] = {
    {"a song every 4 min", 240, 3, true, 0},
    {"a song every 3 min, does not always stop on the level", 180, 3, true, 30},
    {"a song every 2 min", 120, 3, true, 15},
    {"uneven", 240, 6, true, 15},
    {"never sets it", 180, 3, false, 0},
};

class MobeatzGuidedPowerTest : public PowerTraining, public testing::WithParamInterface<Habits> {};

TEST_P(MobeatzGuidedPowerTest, HoldsThePowerWithoutAPauseAndWithoutTalkingTooMuch) {
    ticks = 1;
    trainer.takesLevels = false;
    trainer.basis = 0.3;
    trainer.perLevel = 0.12; // 160 W: level 13 at 88 rpm, 7 at 145 rpm
    control.setMaximumLevel(25);
    control.setTarget(160);
    for (const bool known : {false, true}) { // the first training on this trainer, and the next one
        LevelGuide guide;
        Person person(trainer, GetParam());
        Heard heard;
        int second = 0, inside = 0;
        QObject::connect(&guide, &LevelGuide::due, [&](int from, int to) {
            heard.add(second, from, to);
            person.told(to);
        });
        trainer.cadence = 88;
        trainer.press(8);
        run(10);
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
        for (; second < minutes * 60; second++) {
            person.second();
            trainer.cadence = person.cadence(second);
            run(1);
            guide.update(resistance, now, false, control.pace());
            ASSERT_EQ(Control::Active, control.state()) << second << " s: " << qPrintable(control.lastText());
            ASSERT_LE(resistance.wanted(), 25);
            inside += qAbs(trainer.power(trainer.currentResistance().value()) - 160) <= 16;
        }
        inside = 100 * inside / (minutes * 60);
        heard.print(known ? "Watt, known trainer" : "Watt, new trainer", GetParam(), inside);
        EXPECT_LE(heard.all, 30) << "about one a minute";
        EXPECT_GE(inside, GetParam().obeys ? 70 : 0);
        control.stop();
    }
    EXPECT_TRUE(sent().isEmpty()) << "no command, not even one";
}
INSTANTIATE_TEST_SUITE_P(Persons, MobeatzGuidedPowerTest, testing::ValuesIn(habits));

class MobeatzGuidedPulseTest : public PulseTraining, public testing::WithParamInterface<Habits> {};

TEST_P(MobeatzGuidedPulseTest, HoldsThePulseWithoutAPauseAndWithoutTalkingTooMuch) {
    LevelGuide guide;
    Person person(trainer, GetParam());
    Heard heard;
    int second = 0;
    QObject::connect(&guide, &LevelGuide::due, [&](int from, int to) {
        heard.add(second, from, to);
        person.told(to);
    });
    trainer.takesLevels = false;
    trainer.sends = PulseTrainer::None;
    trainer.press(8);
    control.setTarget(135);
    control.setMaximumLevel(25);
    double pulse = 110;
    QVector<double> waiting;
    int over = 0, inside = 0;
    const auto train = [&](int clock) {
        const double cadence = person.cadence(clock);
        const double power = cadence * (0.3 + 0.12 * trainer.currentResistance().value());
        waiting.append(135 + 0.35 * (power - 160) + 0.1 * (cadence - 110)); // follows 10 s later, and slowly
        pulse += ((waiting.size() > 10 ? waiting.takeFirst() : waiting.first()) - pulse) / 28;
        trainer.second();
        trainer.setCadence(cadence);
        trainer.setWatts(power);
        trainer.setHeart(qRound(pulse + 0.8 * std::sin(clock / 7.0) + person.noise()));
        now += 1000;
        tick();
        guide.update(resistance, now, control.urgent(), this->power.pace());
    };
    for (int i = 0; i < 60; i++)
        train(0);
    ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
    for (; second < minutes * 60; second++) {
        person.second();
        train(second);
        ASSERT_EQ(Control::Active, control.state()) << second << " s: " << qPrintable(control.lastText());
        over += pulse > 145;
        inside += qAbs(pulse - 135) <= 5;
    }
    EXPECT_TRUE(sent().isEmpty()) << "no command, not even one";
    heard.print("Puls", GetParam(), 100 * inside / (minutes * 60));
    EXPECT_LE(heard.all, 40) << "about two for each song, and again when the pulse is too high";
    EXPECT_LE(over, GetParam().obeys ? 90 : 180);
    std::cout << "   more than 10 bpm over the target: " << over << " s" << std::endl;
}
INSTANTIATE_TEST_SUITE_P(Persons, MobeatzGuidedPulseTest, testing::ValuesIn(habits));

} // namespace
