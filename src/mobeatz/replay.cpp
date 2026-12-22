#include "replay.h"

#include <QMap>
#include <cmath>

namespace {

/** Seconds in a row that become one section. */
struct Stretch {
    int seconds = 0;
    QMap<int, int> levels; // seconds at each level

    /** The one in the middle of all seconds: a short peak does not move it, and it was really trained. */
    int level() const {
        int passed = 0;
        for (auto one = levels.cbegin(); one != levels.cend(); ++one) {
            passed += one.value();
            if (passed * 2 >= seconds)
                return one.key();
        }
        return 0;
    }
    void add(int level, int duration) {
        levels[level] += duration;
        seconds += duration;
    }
    void add(const Stretch &other) {
        for (auto one = other.levels.cbegin(); one != other.levels.cend(); ++one)
            add(one.key(), one.value());
    }
};

QVector<Stretch> stretches(const QVector<double> &resistance) {
    QVector<Stretch> all;
    int level = 0, missing = 0;
    for (const double value : resistance) {
        if (std::isnan(value) && level == 0) {
            missing++; // belongs to the first level
            continue;
        }
        const int now = std::isnan(value) ? level : qRound(value);
        if (now != level)
            all.append(Stretch());
        level = now;
        all.last().add(level, 1 + missing);
        missing = 0;
    }
    return all;
}

} // namespace

QVector<PlanSection> Replay::sections(const QVector<double> &resistance) {
    QVector<Stretch> all = stretches(resistance);
    // The shortest ones first go to the neighbour with the nearest level
    for (int shortest = 1; shortest < shortestSection; shortest++) {
        for (int i = 0; i < all.size() && all.size() > 1;) {
            if (all.at(i).seconds > shortest) {
                i++;
                continue;
            }
            const int level = all.at(i).level();
            const bool left = i > 0 && (i + 1 == all.size() ||
                                        qAbs(all.at(i - 1).level() - level) <= qAbs(all.at(i + 1).level() - level));
            i = left ? i - 1 : i;
            all[i].add(all.at(i + 1));
            all.remove(i + 1);
            // Its level may now be the one of a neighbour
            while (i + 1 < all.size() && all.at(i + 1).level() == all.at(i).level()) {
                all[i].add(all.at(i + 1));
                all.remove(i + 1);
            }
            while (i > 0 && all.at(i - 1).level() == all.at(i).level()) {
                all[i - 1].add(all.at(i));
                all.remove(i--);
            }
        }
    }
    QVector<PlanSection> sections;
    for (const Stretch &stretch : qAsConst(all))
        sections.append(PlanSection{stretch.seconds, PlanSection::Resistance, stretch.level()});
    return sections;
}
