#ifndef MOBEATZ_TRAININGFIGURES_H
#define MOBEATZ_TRAININGFIGURES_H

#include "pulsepower.h"
#include "training.h"

#include <QMap>

/**
 * What comparisons and trends need of the courses of a training. Computed once, stored with the training, because
 * reading a FIT file takes long. Stored without the corrections, all watts here grow with the factor.
 */
struct TrainingFigures {
    /** Raise it when of() computes something else, the stored ones are then computed again. */
    static constexpr int version = 3;
    static constexpr int warmingUp = 300; // seconds, the pulse is still climbing, whatever the power

    QVector<int> zoneSeconds = QVector<int>(5); // zone 1 to 5, with the limits the training was stored with
    double best5 = std::numeric_limits<double>::quiet_NaN();  // highest average over 5 minutes in W
    double best20 = std::numeric_limits<double>::quiet_NaN(); // over 20 minutes
    /** The same on a bike and in one go, without a pause in between. NaN on other trainers. */
    double bikeBest20 = std::numeric_limits<double>::quiet_NaN();

    struct Pulse {
        int seconds = 0;
        double watts = 0; // sum over the seconds
    };
    /** By bpm: the seconds after warming up, with the average power of the minute that led to this pulse. */
    QMap<int, Pulse> pulses;

    /** Of the Puls-Leistungs-Kurve, see PulsePower. The drop in percent, no correction changes it. */
    double efficiencyDrop = std::numeric_limits<double>::quiet_NaN();
    PulseByPower pulseByPower;

    static TrainingFigures of(const Training &training);

    /** 1 to 5, average over the time with a pulse. NaN without one. */
    double averageZone() const;
    /** Average power in W while the pulse was within 3 bpm of this one. NaN if that was for less than 2 minutes. */
    double powerAt(int pulse) const;
    void scale(double powerFactor);

    /** For the database. */
    QString toString() const;
    static TrainingFigures fromString(const QString &text);

    /** Highest average over this many seconds in a row, without pedaling counts as 0. NaN if it was shorter. */
    static double best(const QVector<double> &course, int seconds);
    /** In every second the average of the last ones, up to it. NaN where the course has no value. */
    static QVector<double> smoothed(const QVector<double> &course, int seconds);
};

#endif // MOBEATZ_TRAININGFIGURES_H
