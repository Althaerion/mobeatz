#ifndef MOBEATZ_CONNECTIONGAP_H
#define MOBEATZ_CONNECTIONGAP_H

#include "traininghandover.h"

#include <QObject>
#include <QPointer>
#include <memory>

/**
 * The Verbindungslücke: the part of a training without a connection to the trainer, for every driver. It begins when the
 * connection is lost, not when the trainer falls silent, and ends with the first values after it. The time goes on, all
 * else stands still. After the longest one its time becomes a pause.
 *
 * A pause at the trainer is none: it tells before it falls silent.
 */
class ConnectionGap : public QObject {
    Q_OBJECT
  public:
    /** s, else shorter only in tests. */
    int longest = 5 * 60;

    explicit ConnectionGap(QObject *parent = nullptr) : QObject(parent) {}
    /** Called some times a second, before anybody reads the device. Null without one. */
    void update(bluetoothdevice *device);
    /** It goes on by itself once the person pedals on the trainer that is back. */
    bool waiting() const { return m_paused; }
    /** The device is paused and goes on as after a long gap, once the person pedals. */
    void waitForMovement(bluetoothdevice *device);
    /** The training is over, waiting too. */
    void trainingFinished() { m_paused = false; }

  public slots:
    /** The person paused the trainer itself, or went on there. */
    void setPausedAtTrainer(bool paused);

  signals:
    /** The device is paused and its clock is back at this second, where the gap began. seconds: what was taken away,
        0 for a pause at the trainer. */
    void becamePause(int clock, int seconds);
    /** The person pedals again after becamePause(). */
    void movingAgain();

  private:
    QPointer<bluetoothdevice> m_device;
    std::unique_ptr<TrainingHandover> m_before; // the training when the gap began, null without a gap
    QDateTime m_pausedAt;                       // at the trainer
    bool m_paused = false;                      // by becamePause() and nobody has gone on since
};

#endif // MOBEATZ_CONNECTIONGAP_H
