#ifndef MOBEATZ_TRAININGSUMMARY_H
#define MOBEATZ_TRAININGSUMMARY_H

#include "progress.h"

#include <QHash>
#include <QObject>
#include <QThread>
#include <QVariantMap>
#include <atomic>

class TrainingStore;

/**
 * What a training has brought (Zusammenfassung), for the page right after it: time in the zones, new best values, and
 * the last similar training beside it. Only facts, no score. What is known without a file is there at once, the rest
 * follows from a thread, that of the earlier trainings from TrainingComparison.
 *
 * The training has no Trainingsart yet, so "similar" is Progress::similar() and not comparable().
 */
class TrainingSummary : public QObject {
    Q_OBJECT
    /**
     * Empty without a training. At once: id, title, start, seconds, device, simulated, test (a Standardtest),
     * averagePower, averageHeart, efficiency. "read" is true when the rest is there: valid, zoneSeconds, zoneLimits,
     * efficiencyDrop, pulseAtPower (NaN if this training has none). "bests" (id, value, before, date), "bestsNote",
     * "similar" (values as above, empty without one) and "comparison" (text) grow with the earlier trainings.
     */
    Q_PROPERTY(QVariantMap result READ result NOTIFY changed)

  public:
    explicit TrainingSummary(TrainingStore *store);
    ~TrainingSummary();

    QVariantMap result() const { return m_result; }
    /** The training with this id, none with an empty one: the page is closed. */
    Q_INVOKABLE void show(const QString &id);

  signals:
    void changed();

  private:
    void storeChanged();
    void read();
    void update();
    void compare(QVariantMap &result) const;
    /** It has something to say about the person, and enough of it. */
    bool judged() const;

    TrainingStore *m_store;
    TrainingInfo m_info;
    TrainingFigures m_figures; // of m_info, once m_read
    bool m_read = false;
    bool m_valid = false;
    QList<TrainingInfo> m_all;
    QHash<QString, TrainingFigures> m_known; // of the earlier trainings, with the corrections
    QThread *m_reading = nullptr;
    int m_request = 0;
    std::atomic<bool> m_stopping{false};
    QVariantMap m_result;
};

#endif // MOBEATZ_TRAININGSUMMARY_H
