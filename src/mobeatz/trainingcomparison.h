#ifndef MOBEATZ_TRAININGCOMPARISON_H
#define MOBEATZ_TRAININGCOMPARISON_H

#include "progress.h"

#include <QObject>
#include <QSet>
#include <QThread>
#include <QVariantMap>
#include <atomic>

class TrainingStore;

/**
 * Trainings beside each other and over the weeks, for the page "Vergleich und Trends". Files are only read on a thread
 * of its own: the figures of every training once, after that they come out of the database.
 */
class TrainingComparison : public QObject {
    Q_OBJECT
    /** Figures of trainings are being computed, done of total. */
    Q_PROPERTY(bool running READ running NOTIFY progressed)
    Q_PROPERTY(int done READ done NOTIFY progressed)
    Q_PROPERTY(int total READ total NOTIFY progressed)
    /**
     * What compare() has read: "trainings" (values and courses of each), "seconds" (of the longest), "step" (seconds
     * from one point of a course to the next), "pulse" (bpm of powerAtPulse), "comparable" (all by the rule). Empty
     * until it is there.
     */
    Q_PROPERTY(QVariantMap compared READ compared NOTIFY comparedChanged)

  public:
    explicit TrainingComparison(TrainingStore *store);
    ~TrainingComparison();

    bool running() const { return m_total > 0; }
    int done() const { return m_done; }
    int total() const { return m_total; }
    QVariantMap compared() const { return m_compared; }

    /** The page is open: computes the figures that are missing, now and whenever a training is added. */
    Q_INVOKABLE void open();
    /** The page is closed. What is being computed is finished and stored. */
    Q_INVOKABLE void close();
    /** Computes them also without the page, for TrainingSummary. */
    void setNeeded(bool needed);

    /**
     * Trends of the last weeks. first: id of the training whose group to show, empty or unknown is the newest group
     * with enough trainings.
     */
    Q_INVOKABLE QVariantMap trends(const QString &first, int weeks) const;
    /** The trainings to choose from, newest first. "comparable": with the first of the chosen ones. */
    Q_INVOKABLE QVariantList candidates(const QStringList &chosen) const;
    /** Reads two to four trainings, see compared. Fewer than two forget them. */
    Q_INVOKABLE void compare(const QStringList &ids);

  signals:
    void progressed();
    void comparedChanged();
    /** Trainings or figures have changed, trends() and candidates() say something else. */
    void changed();
    /** Computed and stored, without the corrections. */
    void figured(const QString &id, const TrainingFigures &figures);

  private:
    QVector<Progress::Entry> entries() const;
    void storeChanged();
    void update();

    TrainingStore *m_store;
    QThread *m_figuring = nullptr;
    QThread *m_reading = nullptr;
    std::atomic<bool> m_stopping{false};
    QSet<QString> m_unreadable; // not tried again before the next start
    bool m_open = false;
    bool m_needed = false;
    int m_done = 0;
    int m_total = 0;
    QStringList m_ids;
    int m_request = 0;
    QVariantMap m_compared;
};

#endif // MOBEATZ_TRAININGCOMPARISON_H
