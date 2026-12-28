#ifndef MOBEATZ_STUDIOPERSON_H
#define MOBEATZ_STUDIOPERSON_H

#include "pulsetraining.h"

#include <iostream>
#include <map>

// Trainings of 30 minutes as in the studio (Halbautomatik): the trainer takes no levels, the person sets them herself
// some seconds after she was told, passes levels in between, and does not always stop on the one that was said. Her
// cadence follows the music.

constexpr int studioMinutes = 30;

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
        std::cout << what << ", " << habits.name << ": " << all << " sentences in " << studioMinutes << " minutes, " << down
                  << " of them down, at least " << closest << " s apart, " << inside << " % in the window. Levels:";
        for (const auto &[count, times] : steps)
            std::cout << " " << count << " (" << times << "x)";
        std::cout << std::endl;
    }
};

#endif // MOBEATZ_STUDIOPERSON_H
