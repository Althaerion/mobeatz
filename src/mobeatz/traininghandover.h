#ifndef MOBEATZ_TRAININGHANDOVER_H
#define MOBEATZ_TRAININGHANDOVER_H

#include "devices/bluetoothdevice.h"

/**
 * The running training on its way from one driver to another one for the same trainer. The drivers hold time, distance
 * and all other totals, a new one would begin at 0. Until it is connected it counts the time as after a lost
 * connection.
 */
class TrainingHandover {
  public:
    explicit TrainingHandover(const bluetoothdevice &from);
    /** Call it before the new driver has got its first packet. */
    void giveTo(bluetoothdevice &to) const;
    /** The time since from was read does not count: there was no device meanwhile. */
    void skipTimeUntilNow() { m_lastUpdate = DriverDateTime::currentDateTime(); }
    /** The clock of the training since from was read, in s. */
    double secondsSince(bluetoothdevice &device) const { return device.elapsed.value() - metric(m_totals.at(0)).value(); }

    /** Gives a stored training (Training::lines()) to the driver, which has just begun one: the time since then does not
        count. modes: Evaluation::changes(), in seconds of the training. */
    static void resume(bluetoothdevice &device, const QList<SessionLine> &lines, const QVector<Evaluation::Change> &modes);

    /** The driver has taken over a training or lost its connection, and got nothing from the trainer since: its 0 says
        nothing about the trainer. */
    static bool waitsForValues(bluetoothdevice &device);
    /** Now there is nothing from the trainer, the values of the driver are old. The pulse may come from a belt. */
    static bool valuesMissing(bluetoothdevice &device) { return !device.connected() || waitsForValues(device); }
    /** The trainer was connected in this training, by this driver or one before it. */
    static bool begun(const bluetoothdevice &device) { return !device._firstUpdate; }
    /** See bluetoothdevice::countTimeWithoutConnection(), most drivers do not call it. */
    static void countTime(bluetoothdevice &device) { device.countTimeWithoutConnection(); }

  private:
    /** The same metrics of two drivers. */
    static const QVector<metric bluetoothdevice::*> &totals();
    static const QVector<metric bluetoothdevice::*> &counts();
    static const QVector<metric bluetoothdevice::*> &readings();

    QVector<metric> m_totals, m_counts, m_readings;
    metric m_heartZones[bluetoothdevice::maxhrzone];
    QVector<Evaluation::Change> m_modes;
    bluetoothdevice::QDateTime m_lastUpdate;
    double m_withoutConnection;
    bool m_begun, m_paused;

    static quint64 received(bluetoothdevice &device);
};

#endif // MOBEATZ_TRAININGHANDOVER_H
