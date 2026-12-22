#ifndef MOBEATZ_STANDARDTEST_H
#define MOBEATZ_STANDARDTEST_H

#include "training.h"
#include "trainingplan.h"

/**
 * The Standardtest: warm up, 20 minutes at a level the person has chosen, cool down. Only the 20 minutes count. These
 * are its rules, StandardTests follows the running one and compares the stored ones.
 */
namespace StandardTest {

constexpr int warmingUp = 300, scored = 1200, coolingDown = 300; // seconds

/** The Vorgabe for this level. */
TrainingPlan plan(int level);
/** The level of the Standardtest with this Vorgabe (TrainingInfo::plan or PlanState::id), 0 if it is none. */
int levelOf(const QString &plan);

/** What the courses of a training do not tell. It is stored behind the id of the Vorgabe in TrainingInfo::plan. */
struct Run {
    int level = 0;       ///< 0: no Standardtest
    int begin = 0;       ///< Second of the training at which the test began
    int from = -1;       ///< and at which the scored part began, -1 if it never did
    int to = -1;         ///< and ended
    int warmUpPause = 0; ///< Seconds
    int pause = 0;       ///< In the scored part
    bool interrupted = false; ///< The connection broke before the end of the scored part
    bool levelReported = true; ///< False: the level is the commanded or a computed one, or there is none
    QString driver;      ///< Class of the driver in QZ, each decodes the values in its own way

    bool complete() const { return !interrupted && from >= 0 && to - from >= scored - 20; }
    QString toString() const;
    static Run fromString(const QString &plan);
};

struct Result {
    int level = 0; ///< 0: no Standardtest
    /** Why it does not count, one sentence each. Empty: it counts. */
    QStringList reasons;
    bool levelReported = false;
    // Of the scored part, NaN is missing
    double power = std::numeric_limits<double>::quiet_NaN();
    double heart = std::numeric_limits<double>::quiet_NaN();
    double firstHeart = std::numeric_limits<double>::quiet_NaN(); ///< First half
    double secondHeart = std::numeric_limits<double>::quiet_NaN();

    double efficiency() const { return power / heart; }
    /** bpm from the first half to the second one */
    double heartRise() const { return secondHeart - firstHeart; }

    static Result of(const Training &training);
};

/** What keeps a test out of the series of another one, "Stufe 12 statt 10". Empty: they may be compared. */
QString difference(const TrainingInfo &test, const TrainingInfo &reference);

} // namespace StandardTest

#endif // MOBEATZ_STANDARDTEST_H
