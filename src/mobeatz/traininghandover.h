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
    /** The driver has taken over a training and got no speed yet: its 0 says nothing about the trainer. */
    static bool waitsForValues(bluetoothdevice &device);

  private:
    /** The same metrics of two drivers. */
    static const QVector<metric bluetoothdevice::*> &totals();
    static const QVector<metric bluetoothdevice::*> &counts();
    static const QVector<metric bluetoothdevice::*> &readings();

    QVector<metric> m_totals, m_counts, m_readings;
    metric m_heartZones[bluetoothdevice::maxhrzone];
    QVector<Evaluation::Change> m_modes;
    bluetoothdevice::QDateTime m_lastUpdate;
    bool m_begun, m_paused;
};

#endif // MOBEATZ_TRAININGHANDOVER_H
