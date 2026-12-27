#ifndef MOBEATZ_TRAININGRESUME_H
#define MOBEATZ_TRAININGRESUME_H

#include "training.h"

#include <QObject>
#include <QVariantMap>

class MobeatzApp;
class bluetoothdevice;

/**
 * Fortsetzen: whether the last training can go on, and the answer of the person. MobeatzApp::resumeTraining() does it,
 * as soon as a trainer of the same kind is connected.
 *
 * What a crash has cut off is stored first, before QZ writes over its backups. From there on it is a training like any
 * other one, whatever the answer is.
 */
class TrainingResume : public QObject {
    Q_OBJECT
    /** The training that can go on, empty without one: id, start, end, seconds, trainer. */
    Q_PROPERTY(QVariantMap offer READ offer NOTIFY changed)
    /** The question has to come by itself: the next training would begin with the first movement, without a button. */
    Q_PROPERTY(bool asking READ asking NOTIFY changed)
    /** The person has chosen to go on, it waits for the trainer. */
    Q_PROPERTY(bool waiting READ waiting NOTIFY changed)
    /** It is known whether the trainings of a crash can go on. The others are asked for by TrainingsLayer. */
    Q_PROPERTY(bool ready READ ready NOTIFY changed)

  public:
    /** A new training of this length has begun for good, s. Until then its seconds become part of the pause. */
    static constexpr int longestStart = 60;

    /** A member of app, after its LiveState. */
    explicit TrainingResume(MobeatzApp *app) : m_app(app) {}

    QVariantMap offer() const { return m_offer; }
    bool asking() const { return m_asking; }
    bool waiting() const { return !m_waiting.isEmpty(); }
    bool ready() const { return m_ready; }

    /** Called some times a second, before anybody reads the device. Null without one. */
    void update(bluetoothdevice *device);
    /** What the running training has to note, see TrainingStore::track(). */
    QString state(bluetoothdevice *device) const;

    /** The person wants it to go on, without a trainer once there is one. False if that is not possible, it stays stored
        as it is. */
    Q_INVOKABLE bool resume();
    /** The person wants a new one. This one is not offered again before the app is started again. */
    Q_INVOKABLE void decline();

  signals:
    void changed();
    /** It goes on, paused until somebody moves. */
    void resumed();

  private:
    void secureInterrupted();

    MobeatzApp *m_app;
    QVariantMap m_offer;
    bool m_asking = false;
    bool m_ready = false;
    TrainingInfo m_interrupted; // stored by secureInterrupted()
    QString m_declined, m_waiting; // ids
    bool m_connected = false;
};

#endif // MOBEATZ_TRAININGRESUME_H
