#ifndef MOBEATZ_TRAININGRESUME_H
#define MOBEATZ_TRAININGRESUME_H

#include <QObject>
#include <QVariantMap>

class MobeatzApp;
class bluetoothdevice;

/**
 * Fortsetzen: whether the last training can go on, and the answer of the person. MobeatzApp::resumeTraining() does it,
 * as soon as a trainer of the same kind is connected.
 */
class TrainingResume : public QObject {
    Q_OBJECT
    /** The training that can go on, empty without one: id, start, end, seconds, trainer. */
    Q_PROPERTY(QVariantMap offer READ offer NOTIFY changed)
    /** The question has to come by itself: the next training would begin with the first movement, without a button. */
    Q_PROPERTY(bool asking READ asking NOTIFY changed)

  public:
    /** A new training of this length has begun for good, s. Until then its seconds become part of the pause. */
    static constexpr int longestStart = 60;

    /** A member of app, after its LiveState. */
    explicit TrainingResume(MobeatzApp *app) : m_app(app) {}

    QVariantMap offer() const { return m_offer; }
    bool asking() const { return m_asking; }

    /** Called some times a second, before anybody reads the device. Null without one. */
    void update(bluetoothdevice *device);
    /** What the running training has to note, see TrainingStore::track(). */
    QString state(bluetoothdevice *device) const;

    /** The person wants it to go on. False if that is not possible, it stays stored as it is. */
    Q_INVOKABLE bool resume();
    /** The person wants a new one. This one is not offered again before the app is started again. */
    Q_INVOKABLE void decline();

  signals:
    void changed();
    /** It goes on, paused until somebody moves. */
    void resumed();

  private:
    MobeatzApp *m_app;
    QVariantMap m_offer;
    bool m_asking = false;
    QString m_declined; // id
};

#endif // MOBEATZ_TRAININGRESUME_H
