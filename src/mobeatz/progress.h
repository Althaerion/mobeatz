#ifndef MOBEATZ_PROGRESS_H
#define MOBEATZ_PROGRESS_H

#include "trainingfigures.h"

/** The rules for comparing trainings and for saying that something has changed. */
namespace Progress {

struct Entry {
    TrainingInfo info;
    TrainingFigures figures;
};

/** Excluded and simulated trainings are in no comparison, trend or best value. */
bool counts(const TrainingInfo &info);

/**
 * Same machine, the shorter one at least three quarters as long, and the same Vorgabe or an average zone at most half a
 * zone apart. A Standardtest is similar only to one under the same conditions, see StandardTest::difference(). Two
 * different Trainingsarten are not similar, one that is not entered (yet) does not matter.
 */
bool similar(const Entry &a, const Entry &b);

/** Similar and of the same Trainingsart. A training without one is comparable with none. */
bool comparable(const Entry &a, const Entry &b);

/** Trainings that are comparable with the first of them. */
using Group = QVector<int>; // indexes of the entries
/** entries: newest first. A group for every training that is in no group before. */
QVector<Group> groups(const QVector<Entry> &entries);

struct Point {
    QDateTime date;
    double value;
};

/** How a change of the values is judged and said. */
struct Scale {
    bool lessIsBetter = false;
    QString unit; // of the change, empty is percent of the value. For values around 0, where percent say nothing
};

/**
 * The straight line through the values with the least squares. It says that something has changed only if the slope
 * would be rare for values that only scatter as much around the line as these do.
 */
struct Trend {
    Scale scale;
    enum State { TooFew, TooShort, Same, Better, Worse };
    State state = TooFew;
    int count = 0;
    double days = 0; // from the first to the last training
    double before = 0, after = 0; // the line at the first and at the last training
    double percent() const { return (after / before - 1) * 100; }
    /** In the unit of the scale. */
    double change() const { return scale.unit.isEmpty() ? percent() : after - before; }
};
constexpr int neededTrainings = 4;
constexpr int neededDays = 7;
/** NaN does not count. */
Trend trend(const QVector<Point> &points, const Scale &scale = Scale());
/** "Effizienz +6 % in 6 Wochen", or why there is no statement. */
QString statement(const QString &name, const Trend &trend);

} // namespace Progress

#endif // MOBEATZ_PROGRESS_H
