#include "levelguide.h"
#include "powertraining.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>

namespace {

// Trainings of 30 minutes as in the studio (Halbautomatik): the trainer takes no levels, the person sets them herself
// some seconds after she was told, passes levels in between, and does not always stop on the one that was said. Her
// cadence follows the music.

constexpr int minutes = 30;

struct Habits {
    const char *name;
    int songs;        // s, each
    double uneven;    // rpm
    bool obeys;       // else she never changes the level
    int oddOnes;      // % of the times she stops a level beside the wanted one
};

/** Sets the levels at the trainer. */
class Person {
  public:
    Person(PulseTrainer &trainer, const Habits &habits) : m_trainer(trainer), m_habits(habits) {}
    double noise() {
        m_seed = quint32(quint64(m_seed) * 16807 % 2147483647);
        return m_seed / 2147483647.0 - 0.5;
    }
    void told(int to) {
        if (!m_habits.obeys)
            return;
        if (m_goal == 0)
            m_wait = 2 + int((noise() + 0.5) * 4); // to look, and to reach the buttons
        m_goal = qMax(1, to + ((noise() + 0.5) * 100 < m_habits.oddOnes ? (noise() > 0 ? 1 : -1) : 0));
    }
    void second() {
        if (m_goal == 0 || m_wait-- > 0)
            return;
        const int level = qRound(m_trainer.currentResistance().value()), step = 1 + int((noise() + 0.5) * 3);
        const int next = level < m_goal ? qMin(m_goal, level + step) : qMax(m_goal, level - step);
        m_trainer.press(next);
        m_wait = 1;
        if (next == m_goal)
            m_goal = 0;
    }
    double cadence(int second) {
        const double songs[] = {88, 128, 100, 145, 85, 115, 138, 95};
        const double wanted = songs[second / m_habits.songs % 8];
        m_legs = m_legs == 0 ? wanted : m_legs + (wanted - m_legs) * 0.5;
        m_sway = m_sway * 0.7 + noise() * m_habits.uneven;
        return m_legs + m_sway;
    }

  private:
    PulseTrainer &m_trainer;
    Habits m_habits;
    quint32 m_seed = 11;
    int m_goal = 0, m_wait = 0;
    double m_legs = 0, m_sway = 0;
};

/** What she heard. */
struct Heard {
    int all = 0, down = 0;
    std::map<int, int> steps;
    int closest = 9999, before = -9999; // s between two
    void add(int second, int from, int to) {
        all++;
        down += to < from;
        steps[qAbs(to - from)]++;
        closest = qMin(closest, second - before);
        before = second;
    }
    void print(const char *what, const Habits &habits, int inside) const {
        std::cout << what << ", " << habits.name << ": " << all << " sentences in " << minutes << " minutes, " << down
                  << " of them down, at least " << closest << " s apart, " << inside << " % in the window. Levels:";
        for (const auto &[count, times] : steps)
            std::cout << " " << count << " (" << times << "x)";
        std::cout << std::endl;
    }
};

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
            guide.update(resistance, now);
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
        guide.update(resistance, now);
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
    EXPECT_LE(heard.all, 30) << "about one a minute";
    EXPECT_LE(over, GetParam().obeys ? 90 : 180);
    std::cout << "   more than 10 bpm over the target: " << over << " s" << std::endl;
}
INSTANTIATE_TEST_SUITE_P(Persons, MobeatzGuidedPulseTest, testing::ValuesIn(habits));

} // namespace
