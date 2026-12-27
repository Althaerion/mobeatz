#ifndef MOBEATZ_SIMULATEDBIKE_H
#define MOBEATZ_SIMULATEDBIKE_H

#include "bikesimulation.h"
#include "devices/bike.h"

#include <QTimer>

/**
 * The simulated trainer when it is a spinning bike: levels 0 to 100, turned by hand. Like the drivers of ICG bikes it
 * takes no command of the app for the resistance.
 */
class SimulatedBike : public bike {
    Q_OBJECT
  public:
    /** The setting that makes the simulator of QZ (fakedevice_elliptical) this bike. */
    static const QString key;
    static bool chosen();

    SimulatedBike();
    bool connected() override { return true; }
    uint16_t watts() override { return uint16_t(m_watt.value()); }
    resistance_t maxResistance() override { return 100; }
    void clearStats() override;

    /** Lets the simulated person train for the given time, however long that takes in reality. */
    void advance(double seconds);
    /** The person turns the knob at the bike to this level. It shows with the next second. */
    void pressResistance(double level) { m_simulation.setLevel(level); }
    double pressedResistance() const { return m_simulation.level(); }
    /** Another person, see BikeSimulation. */
    void setPerson(double cadence, double pulseDelay) { m_simulation.setPerson(cadence, pulseDelay); }

  public slots:
    void heartRate(uint8_t heart) override { Q_UNUSED(heart) } // the pulse comes from the simulation, not from a belt

  private:
    void update();
    void simulateSecond();

    BikeSimulation m_simulation;
    double m_time = 0; // passed, but not simulated yet
    QTimer m_timer;
    QDateTime m_lastUpdate = QDateTime::currentDateTime();
    bool m_announced = false;
};

#endif // MOBEATZ_SIMULATEDBIKE_H
