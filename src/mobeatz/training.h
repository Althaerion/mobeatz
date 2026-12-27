#ifndef MOBEATZ_TRAINING_H
#define MOBEATZ_TRAINING_H

#include "evaluation.h"
#include "pulseevent.h"
#include "sessionline.h"

#include <QDateTime>
#include <QStringList>
#include <QVariantList>
#include <QVector>
#include <limits>

/** What mobeatz.sqlite holds of a training. Averages and efficiency have the corrections applied, NaN is missing. */
struct TrainingInfo {
    /** Fixed for the training, from the second it starts at: every export of the training has the same. */
    QString id;
    QDateTime start;
    int seconds = 0; // without pauses
    double averagePower = std::numeric_limits<double>::quiet_NaN();
    double averageHeart = std::numeric_limits<double>::quiet_NaN();
    /** Pulserholung: beats the pulse fell in the minute after the exertion, 0 if it did not. NaN is not measured. */
    double heartRecovery = std::numeric_limits<double>::quiet_NaN();

    QString name; // empty: the automatic one, see title()
    QString kind; // grundlage, intervall, test, locker, empty is not entered
    QStringList tags;
    QString note;
    int effort = 0; // 1 to 10, 0 is not entered

    QVector<int> zoneLimits; // lower limits of the zones 1 to 5 in bpm when it was trained
    int ftp = 0; // in W when it was trained, 0 is not known
    double powerFactor = 1;
    double cadenceFactor = 1;
    bool excluded = false; // from comparisons and trends
    bool simulated = false;
    /** The levels are stored as the trainer shows them. False is unknown: from files, a crash, or before the drivers
        converted those a trainer sends in tenths. */
    bool levelsAsShown = false;
    QString device = QStringLiteral("crosstrainer"); // or "laufband" or "cycling", what was trained on
    QVector<Evaluation::Change> modes; // what the values were corrected with while training, empty is unknown
    /** A break in the training: its second and how long it was. The time of a value is the start, its second and the
        pauses before it. Empty for trainings from files and from before this was noted. */
    struct Pause {
        int second;
        int duration;
    };
    QVector<Pause> pauses;
    QVector<PulseEvent> pulseControl; // what the control by the pulse did
    QString transferState; // to Health Connect: empty is not transferred, waiting, sent, failed
    QString transferError;
    QString plan;       // the Vorgabe it followed
    QString templateId; // id of the training that ran along (Vorlage)
    QStringList recordings; // file names in RawRecorder::folder(), more than one after a reconnection
    QString resume; // ResumeState::toString()

    /** When its last value was measured, about. */
    QDateTime end() const;

    /** The own name, else one with the date. */
    QString title() const;
    bool corrected() const { return powerFactor != 1 || cadenceFactor != 1; }
    /** W per bpm over the whole training, NaN without power or pulse. */
    double efficiency() const { return averagePower / averageHeart; }

    static QString idOf(const QDateTime &start);
};

/** A training with its courses, one value per second. NaN is missing. */
struct Training {
    TrainingInfo info;
    QVector<double> power, heart, cadence, resistance, speed; // speed in km/h
    double calories = 0;
    double distance = 0; // km
    bool cycling = false; // the sport of the file

    bool isValid() const { return !power.isEmpty(); }
    /** The course has ten times the levels of the trainer: only tens, and more than the 25 levels of a Matrix. Tells
        nothing certain for bikes (up to 100 levels), so it is false for them. */
    bool hasTenfoldLevels() const;
    /** Seconds in zone 1 to 5 with the limits the training was stored with. */
    int zoneSeconds(int zone) const;

    static double average(const QVector<double> &course);
    static double highest(const QVector<double> &course);
    /** For a chart, one value per step of seconds. Without average the last one: there is no level between two. */
    static QVariantList condensed(const QVector<double> &course, int step, bool average);

    /**
     * Reads a FIT file as it is. Not valid if it is broken, incomplete or without records. Only for storing: whoever
     * evaluates a training takes TrainingStore::load(), which applies the corrections.
     */
    static Training read(const QString &file);
    /** The lines homeform had for this file, one per second with the gaps, to go on with them (Fortsetzen). Without
        laps, targets and the single beats, a file does not give them back. Empty if read() finds no training. */
    static QList<SessionLine> lines(const QString &file);
};

#endif // MOBEATZ_TRAINING_H
