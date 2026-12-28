#ifndef MOBEATZ_PULSELEARNER_H
#define MOBEATZ_PULSELEARNER_H

#include <QObject>
#include <QPointer>
#include <QStringList>

class PulseControl;
class QThread;
class TrainingStore;

/**
 * Teaches the control by the pulse how the pulse of the person answers, from her last trainings. Begins anew when one of
 * them is added, deleted, corrected or excluded, so nothing of that has to be stored. Reads the files on a thread of its
 * own, and only while the function is on.
 */
class PulseLearner : public QObject {
    Q_OBJECT
  public:
    static constexpr int maximumCount = 10; // trainings: older ones say little about the person of today

    explicit PulseLearner(PulseControl &control) : m_control(control) {}
    ~PulseLearner();

    void setStore(TrainingStore *store);
    /** Something may have changed in the store or in the functions. */
    void update();

  private:
    PulseControl &m_control;
    QPointer<TrainingStore> m_store;
    QStringList m_known; // what the control has learned from
    QThread *m_thread = nullptr;
    bool m_waiting = false; // update() is on its way
};

#endif // MOBEATZ_PULSELEARNER_H
