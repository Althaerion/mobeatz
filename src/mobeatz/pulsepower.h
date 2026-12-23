#ifndef MOBEATZ_PULSEPOWER_H
#define MOBEATZ_PULSEPOWER_H

#include "training.h"

#include <QMap>

/** The seconds at every power and the pulse that followed. In watts of the file, a correction changes only the factor. */
struct PulseByPower {
    struct Pulse {
        int seconds = 0;
        double beats = 0; // sum of the bpm over the seconds
    };
    QMap<int, Pulse> pulses; // by W
    double factor = 1;       // on these W

    /**
     * Average pulse within 10 W of this power. NaN if that was for less than 2 minutes, or less than 30 seconds of it
     * on one side: then the training did not reach this power, and nothing is extrapolated.
     */
    double at(int watts) const;
};

/**
 * The pulse of a training over its power (Puls-Leistungs-Kurve): as measured it runs in loops, because the pulse
 * follows later. Moved by this delay the loops become a band. Seconds without pedaling do not count, neither do those
 * without a pulse, and across a pause no value follows another.
 */
class PulsePower {
  public:
    static constexpr int atWatts = 150;      // where trainings are compared
    static constexpr int shortest = 20 * 60; // seconds
    static constexpr int usualDelay = 40;    // seconds, for the band of a training that does not tell its own
    static constexpr int longestDelay = 120;

    enum Doubt { None, NoValues, TooShort, TooSteady, Unclear };

    /** With the corrections, as of TrainingStore::load(). */
    explicit PulsePower(const Training &training);

    /** Why there is no delay. */
    Doubt doubt() const { return m_doubt; }
    /** Seconds the pulse follows later (Pulsverzögerung), NaN if in doubt. */
    double delay() const { return m_doubt == None ? m_delay : std::numeric_limits<double>::quiet_NaN(); }
    /**
     * By how many percent the efficiency is lower in the second half than in the first, without warming up
     * (Effizienzabfall). NaN under 20 minutes or if values are missing in more than half of a half.
     */
    double drop() const { return m_drop; }
    /** After warming up. */
    const PulseByPower &byPower() const { return m_byPower; }

    /**
     * For QML. "seconds" of the training, "delay", "doubt" (0 is none), "usedDelay", "drop", "pulseAtPower" (NaN is none), "band": watts, low,
     * middle, high (8 of 10 seconds lie between low and high). "moved" (behind the band) and "loops" (as measured):
     * lists "watts" and "pulses", evenly spread over the training, NaN is a gap. Empty without power and pulse.
     */
    QVariantMap toVariant() const;

  private:
    struct Pairs {
        QVector<double> power, heart; // both or none in every second
    };
    Pairs pairs(int delay, int from) const;
    void findDelay(int seconds);
    void findDrop(const Pairs &pairs, int middle);
    static QVariantMap thinned(const Pairs &pairs);
    static QVariantList band(const Pairs &pairs);

    QVector<double> m_power, m_heart; // with the pauses in them, missing there
    int m_warm = 0;                   // the second warming up is over
    int m_delay = usualDelay;
    Doubt m_doubt = NoValues;
    double m_drop = std::numeric_limits<double>::quiet_NaN();
    PulseByPower m_byPower;
};

#endif // MOBEATZ_PULSEPOWER_H
