#ifndef MOBEATZ_PULSEMODEL_H
#define MOBEATZ_PULSEMODEL_H

#include <QtNumeric>

struct Training;

/**
 * Where the pulse of the person settles at a power and a cadence, learned from her trainings and the running one.
 * Knows nothing about a control.
 *
 *   pulse = form of the day + W * perWatt + rpm * perCadence + minutes * perMinute
 *
 * The pulse follows late, so it is never compared with the power of now but with the one the pulse has felt by now.
 * That way every second teaches something, not only the rare ones where everything is settled. How late it follows
 * (Pulsverzögerung) it finds out by trying some delays at once, the one that was least off counts. The slopes stay
 * between limits, whatever the values say. For what is still open the errors are large.
 *
 * Whoever asks for the next minutes gets an answer from the pulse of now: the model only says how much it changes.
 * How far off that may be it learns, too: with every value it looks what it would have said some minutes ago.
 */
class PulseModel {
  public:
    /** A new training: the slopes stay, the form of the day is open. */
    void begin();
    /** Once a second of a training, also in its pauses (0 W, 0 rpm). NaN is missing. */
    void measured(double power, double cadence, double heart);
    /** All of a stored training, after begin(). */
    void learn(const Training &training);

    /** Where the pulse settles if she goes on so. From the pulse of now, NaN without one. */
    double settles(double power, double cadence) const;
    /** What comes when she goes on so for these seconds. NaN as long as there are too few values, and in the first two
        minutes after a pause: the pulse jumps then. powerError: W, the standard deviation of the power. */
    struct Ahead {
        double pulse = qQNaN();
        double off = qQNaN(); ///< bpm, in 4 of 5 cases it comes at most so far from there
    };
    Ahead ahead(double power, double cadence, double seconds, double powerError = 0) const;
    /** W with which the pulse settles there. careful: rather too few than too many, by what is not known yet. */
    double powerFor(double pulse, double cadence, bool careful) const;
    /** How many W less the same pulse needs with a cadence that is so much faster. careful: less of it. */
    double powerOfCadence(double faster, bool careful) const;
    /** The same as settles(), but only from what is learned: for a minute of a training, without the pulse of now. */
    double predicted(double power, double cadence, double minute) const;
    /** Seconds the pulse follows later, about. */
    int delay() const { return best().delay; }

    /** So many values of 10 s it has learned from. */
    int values() const { return m_values; }
    /** bpm, what predicted() is usually off. NaN while there are too few values to tell. */
    double error() const;
    /** It knows how the pulse answers. */
    bool sure() const;

  private:
    static constexpr int size = 4, kept = 19; // 3 minutes
    struct Track { // what one delay makes of the values
        Track(int delay = 0) : delay(delay) {}
        int delay;
        // Form of the day, per W, per rpm, per minute, and how open each of them is
        double state[size] = {120, 0.4, 0.15, 0.15};
        double open[size][size] = {{25 * 25, 0, 0, 0}, {0, 0.15 * 0.15, 0, 0}, {0, 0, 0.15 * 0.15, 0}, {0, 0, 0, 0.15 * 0.15}};
        double squares = 0; // of what the last values were off, a mean
        // Of this training, felt, in two steps that take half of the delay each
        double power[2] = {0, 0}, cadence[2] = {0, 0};

        // How far off a forecast is, learned from what it would have said in the last minutes
        struct Said {
            double power, cadence, moving, state[size];
        } said[kept] = {}; // with the last values, the newest first
        double calm = 1.28, moved = 1.28; // times what is assumed: without a change, and by one

        void feel(double power, double cadence);
        /** What the pulse says, among all that is still open. weight: of what it was off, in the mean. */
        void learn(double heart, double minute, double weight);
        /** No slope out of its limits. */
        void limit();
        /** bpm on the way that the pulse does not show yet. */
        double moving(const double (&power)[2], const double (&cadence)[2]) const;
        /** bpm a forecast is off. terms: how much of each slope the change has. moving: at its begin and its end. */
        double off(const double (&terms)[size], double before, double after, bool *calmer = nullptr) const;
        /** After learn(). hearts: with the last values, so many. */
        void check(const double *hearts, int count, double learning);
    };
    const Track &best() const;

    static constexpr int usual = 2; // until there are enough values
    Track m_tracks[5] = {15, 25, 40, 60, 90};
    int m_values = 0;

    // Of this training
    double m_seconds = 0;  // with pedaling
    int m_pedaled = 0;     // s since the last pause
    int m_still = 0;       // s without pedaling or its values,
    int m_going = 0;       // and s since these were more than a gap
    double m_sum = 0;      // of the pulse in this value
    int m_count = 0, m_second = 0;
    double m_heart = qQNaN(); // of now, a mean
    double m_hearts[kept] = {}; // with the last values, the newest first
    int m_follow = 0;           // so many of them follow each other
    int m_checked = 0;          // so many forecasts it has looked back at
};

#endif // MOBEATZ_PULSEMODEL_H
