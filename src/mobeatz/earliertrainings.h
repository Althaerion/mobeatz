#ifndef MOBEATZ_EARLIERTRAININGS_H
#define MOBEATZ_EARLIERTRAININGS_H

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <limits>

class LiveState;
class QThread;
class TrainingStore;

/**
 * The last real trainings that are not excluded, for the views that show them behind the current one. Part of the live
 * state. Their files are read once, on a thread of its own and only after a view has asked for them.
 */
class EarlierTrainings : public QObject {
    Q_OBJECT
    /** The oldest first, while loading the newest ones are there already: id, seconds, step (seconds from one value to the next), power (W, NaN is missing). */
    Q_PROPERTY(QVariantList courses READ courses NOTIFY changed)
    /** Files are being read, the courses are not complete. */
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    /** How many there are, also those that are still being read. */
    Q_PROPERTY(int count READ count NOTIFY changed)
    /** Their average efficiency in W per bpm, NaN without one. Known before the courses. */
    Q_PROPERTY(double efficiency READ efficiency NOTIFY changed)

  public:
    static constexpr int maximumCount = 18;
    static constexpr int points = 200; // of a course at most

    explicit EarlierTrainings(const LiveState &live) : m_live(live) {}
    ~EarlierTrainings();

    void setStore(TrainingStore *store);

    QVariantList courses() const { return m_courses; }
    bool loading() const { return m_thread != nullptr; }
    int count() const { return m_count; }
    double efficiency() const { return m_efficiency; }

    /** A view shows them: from now on they follow the store. */
    Q_INVOKABLE void open();
    /** Something may have changed in the store or in the functions. */
    void update();
    void trainingStarted(); // from LiveState
    void trainingResumed(const QString &id); // the same, this one is the current one

  signals:
    void changed();

  private:
    struct Course {
        int seconds = 0; // of the file it was read from
        int step = 1;
        QVector<double> power; // without the correction, empty if the file cannot be read
    };
    struct Job;
    void updateSoon();
    /** What is known by now. Returns the files that have to be read, the newest first. */
    QVector<Job> publish();

    const LiveState &m_live;
    QPointer<TrainingStore> m_store;
    QHash<QString, Course> m_known;
    QThread *m_thread = nullptr;
    QString m_today; // finished, but still on the screen as the current training
    bool m_open = false;
    bool m_waiting = false; // update() is on its way
    QVariantList m_courses;
    int m_count = 0;
    double m_efficiency = std::numeric_limits<double>::quiet_NaN();
};

#endif // MOBEATZ_EARLIERTRAININGS_H
