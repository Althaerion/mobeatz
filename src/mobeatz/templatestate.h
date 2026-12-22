#ifndef MOBEATZ_TEMPLATESTATE_H
#define MOBEATZ_TEMPLATESTATE_H

#include "livehistory.h"
#include "training.h"

#include <QObject>
#include <QVariantList>

class LiveState;

/**
 * An earlier training that runs along with the current one (Vorlage), part of the live state. Both are compared at the
 * same second of the training. Neither counts its pauses, so a pause moves nothing.
 */
class TemplateState : public QObject {
    Q_OBJECT
    /** One is chosen. Stays true when it is shorter than the training, only the gaps are missing then. */
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(QString id READ id NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    /** Its length. Its values are those of the seconds 0 to seconds - 1. */
    Q_PROPERTY(int seconds READ seconds NOTIFY changed)

  public:
    explicit TemplateState(QObject *parent = nullptr) : QObject(parent) {}

    /** training: from TrainingStore::load(), with the corrections applied. False without values, nothing changes then.
        The same one again keeps used(). */
    bool load(const Training &training);
    void clear();

    bool active() const { return !m_info.id.isEmpty(); }
    QString id() const { return m_info.id; }
    QString title() const { return active() ? m_info.title() : QString(); }
    int seconds() const { return m_course.seconds(); }
    const TrainingInfo &info() const { return m_info; }
    /** It ran along with the current training, for the reference in the saved one. */
    bool used() const { return m_used; }

    /** Course of power, heart, cadence or resistance, also beyond the training now. See LiveHistory::series(). */
    Q_INVOKABLE QVariantList series(const QString &metric, double from, double to, int maximumPoints) const;
    Q_INVOKABLE double highest(const QString &metric) const { return m_course.highest(metric); }
    /** Its average efficiency in W per bpm up to this second, or the whole one after its end. NaN without values. */
    Q_INVOKABLE double averageEfficiency(int second) const { return m_course.averageEfficiency(second + 1); }

    /** W above the template over the last 10 seconds of both. NaN without values or when the template is over. */
    double powerGap(const LiveState &live) const;
    /** Efficiency compared to the template in percent, over 30 seconds as the live efficiency. */
    double efficiencyGap(const LiveState &live) const;

    void update(const LiveState &live); // from LiveState

  signals:
    void changed();

  private:
    /** Mean up to the current second of the training, NaN when the template is over. */
    double average(const LiveState &live, const char *metric, int lastSeconds) const;

    TrainingInfo m_info;
    LiveHistory m_course;
    bool m_used = false;
};

#endif // MOBEATZ_TEMPLATESTATE_H
