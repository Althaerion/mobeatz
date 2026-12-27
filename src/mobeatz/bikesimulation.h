#ifndef MOBEATZ_BIKESIMULATION_H
#define MOBEATZ_BIKESIMULATION_H

#include <QtGlobal>

/**
 * A person on a spinning bike whose level (0 to 100) is turned by hand: 30 minutes of a class, then again from the
 * start. The power follows from cadence and level, the pulse follows the power with a delay.
 * Has no clock of its own, as EllipticalSimulation: every call of advance() is one second.
 */
class BikeSimulation {
  public:
    BikeSimulation() { restart(); }
    void restart();

    /** One second. In a pause the program stands still and the pulse calms down. */
    void advance(bool paused);
    /** From here on the program changes only the cadence. Until restart(). */
    void setLevel(double level);
    /** Another person: pedals evenly with this cadence, and the pulse follows with this delay (seconds). */
    void setPerson(double cadence, double pulseDelay) {
        m_evenCadence = cadence;
        m_pulseDelay = pulseDelay;
    }

    /** What the bike needs at this level and cadence, W. */
    static double powerAt(double level, double cadence);

    double level() const { return m_level; }
    double cadence() const { return m_cadence; }
    double power() const { return m_power; }
    double heart() const { return m_heart; }

  private:
    double noise();

    quint32 m_seed;
    int m_second; // of the section
    int m_section;
    double m_level;
    bool m_byHand;
    double m_drift;
    double m_cadence;
    double m_power;
    double m_heart;
    double m_evenCadence = 0; // 0: as the program says
    double m_pulseDelay = 38;
};

#endif // MOBEATZ_BIKESIMULATION_H
