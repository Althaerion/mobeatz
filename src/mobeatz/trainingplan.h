#ifndef MOBEATZ_TRAININGPLAN_H
#define MOBEATZ_TRAININGPLAN_H

#include "trainprogram.h"

#include <QString>
#include <QVariantList>
#include <QVector>

/** One section of a plan: a duration and exactly one target. */
struct PlanSection {
    enum Kind { Zone, Power, Resistance, Cadence };

    int seconds = 0;
    Kind kind = Zone;
    int value = 1; ///< Heart rate zone, W, level or rpm

    /** For display, "Zone 2", "160 W", "Stufe 14" or "78 UPM". */
    QString text() const;
    /** Fixed name for QML and stored data. */
    static QString id(Kind kind);
    /** False for an unknown name. */
    static bool fromId(const QString &id, Kind *kind);
    /** The highest value the editor accepts, the lowest one is 1. */
    static int maximum(Kind kind);

    bool operator==(const PlanSection &other) const {
        return seconds == other.seconds && kind == other.kind && value == other.value;
    }
};

/** Sections that are repeated together. */
struct PlanGroup {
    int times = 1;
    QVector<PlanSection> sections;

    bool operator==(const PlanGroup &other) const { return times == other.times && sections == other.sections; }
};

/**
 * A plan (Vorgabe): groups of sections. The file is a training program of QZ (XML) with the name of the plan in
 * addition, trainprogram::loadXML() reads it like any other.
 */
struct TrainingPlan {
    QString id; ///< Fixed for the life of the plan, trainings refer to it
    QString name;
    QVector<PlanGroup> groups;
    bool builtin = false;
    bool foreign = false; ///< A program of QZ. Can be trained, not edited

    /** All sections in their order, repetitions one by one. */
    QVector<PlanSection> sections() const;
    int seconds() const;
    /** What is wrong with it, in German. Empty when it can be trained. */
    QString error() const;

    bool save(const QString &file) const;
    /** A plan of Mobeatz or a program of QZ. Look at error() for one that cannot be trained. The id is not set. */
    static TrainingPlan load(const QString &file);

    /** For QML: a list of {times, sections: [{seconds, kind, value, text}]}. */
    QVariantList toVariant() const;
    static QVector<PlanGroup> groupsFromVariant(const QVariantList &groups);
    static QVariantMap toVariant(const PlanSection &section);

    /** The delivered plans. */
    static QVector<TrainingPlan> builtins();
};

#endif // MOBEATZ_TRAININGPLAN_H
