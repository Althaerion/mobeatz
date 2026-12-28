#ifndef MOBEATZ_SIMULATEDBIKE_H
#define MOBEATZ_SIMULATEDBIKE_H

#include "bikesimulation.h"
#include "devices/bike.h"
#include "icgbike.h"

#include <QTimer>

/**
 * The simulated trainer when it is a spinning bike: levels 0 to 100, turned by hand. Like the drivers of ICG bikes it
 * takes no command of the app for the resistance. It has their own service with the live values. There it asks for the
 * user data after the connection and takes only an answer to that, in the way we believe that they do.
 */
class SimulatedBike : public bike, public IcgBike {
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

    /** As after a new connection: it asks for the user data. */
    void connectAgain();
    /** The FTP of the bike stays as it is, whatever it gets. */
    void setIgnoresUserData(bool ignores) { m_ignoresUserData = ignores; }

  protected:
    bool canWrite() const override { return true; }
    bool write(const QByteArray &message) override;

  public slots:
    void heartRate(uint8_t heart) override { Q_UNUSED(heart) } // the pulse comes from the simulation, not from a belt

  private:
    void update();
    void simulateSecond();
    void sendLiveValues();

    BikeSimulation m_simulation;
    int m_ftp = 200; // the bike's own
    bool m_ignoresUserData = false;
    bool m_willAsk = true;
    bool m_asked = false; // and got no answer yet
    double m_time = 0; // passed, but not simulated yet
    QTimer m_timer;
    QDateTime m_lastUpdate = QDateTime::currentDateTime();
    bool m_announced = false;
};

#endif // MOBEATZ_SIMULATEDBIKE_H
