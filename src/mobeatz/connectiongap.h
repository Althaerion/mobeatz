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
 */
class ConnectionGap : public QObject {
    Q_OBJECT
  public:
    static constexpr int longest = 5 * 60; // s

    explicit ConnectionGap(QObject *parent = nullptr) : QObject(parent) {}
    /** Called some times a second, before anybody reads the device. Null without one. */
    void update(bluetoothdevice *device);
    /** The training is over: nothing goes on by itself any more. */
    void trainingFinished() { m_paused = false; }

  signals:
    /** The device is paused and its clock is back at this second, where the gap began. seconds: what was taken away. */
    void becamePause(int clock, int seconds);
    /** The connection is back after becamePause() and the person pedals. */
    void movingAgain();

  private:
    QPointer<bluetoothdevice> m_device;
    std::unique_ptr<TrainingHandover> m_before; // the training when the gap began, null without a gap
    bool m_paused = false;                      // by becamePause() and nobody has gone on since
};

#endif // MOBEATZ_CONNECTIONGAP_H
