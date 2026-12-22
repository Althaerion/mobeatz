#ifndef MOBEATZ_ELLIPTICALSIMULATION_H
#define MOBEATZ_ELLIPTICALSIMULATION_H

#include <QtGlobal>

/**
 * A person on an elliptical: 30 minutes of intervals (warm-up, 5 x 2 minutes hard and easy, cool-down), then
 * again from the start. The power follows from cadence and resistance, the pulse follows the power with a delay.
 * Has no clock of its own: every call of advance() is one second, the same calls give the same values.
 */
class EllipticalSimulation {
  public:
    EllipticalSimulation() { restart(); }
    void restart();

    /** One second. In a pause the program stands still and the pulse calms down. */
    void advance(bool paused);
    /** From here on only this changes the resistance, the program goes on without. Until restart(). */
    void setResistance(double resistance) {
        m_resistance = resistance;
        m_commanded = true;
    }

    /** Another person: pedals evenly with this cadence, and the pulse follows with this delay (seconds) and sways
     * a little with the breath. */
    void setPerson(double cadence, double pulseDelay) {
        m_evenCadence = cadence;
        m_pulseDelay = pulseDelay;
    }

    double power() const { return m_power; }
    double cadence() const { return m_cadence; }
    double heart() const { return m_heart + m_sway; }
    double resistance() const { return m_resistance; }
    /** km/h */
    double speed() const { return m_cadence * 0.13; }

  private:
    double noise();

    quint32 m_seed;
    int m_second;
    int m_section;
    double m_resistance;
    bool m_commanded;
    double m_drift;
    double m_effort;
    double m_power;
    double m_cadence;
    double m_heart;
    double m_sway = 0;
    double m_evenCadence = 0; // 0: as the program says
    double m_pulseDelay = 1 / 0.028;
};

#endif // MOBEATZ_ELLIPTICALSIMULATION_H
