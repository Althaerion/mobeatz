#ifndef MOBEATZ_BEATTRACKER_H
#define MOBEATZ_BEATTRACKER_H

#include <complex>
#include <limits>
#include <vector>

/** The beat of the music, from the sound or tapped by the person. */
struct MusicalBeat {
    double bpm = std::numeric_limits<double>::quiet_NaN(); ///< Beats per minute, NaN without any
    double confidence = 0;                                 ///< 0 to 1
    double time = std::numeric_limits<double>::quiet_NaN(); ///< One of the last beats in s, on the clock of the input
};

/**
 * Finds the beat in a sound. It knows nothing of where the sound comes from: a microphone gives samples without an
 * end, other sources only short pieces with gaps between them. Only the last seconds of how strongly the sound changes
 * are kept, never the sound itself.
 */
class BeatTracker {
  public:
    /** From this confidence on the beat may be used. Speech and noise stay below. */
    static constexpr double sure = 0.5;

    /** The next piece of the sound, -1 to 1. It should last at least 24 ms when there is a gap before it.
        time: of its first sample in s, on any clock that only goes forward. */
    void add(const float *samples, int count, double rate, double time);
    /** The beat at the end of what was added. */
    const MusicalBeat &beat() const { return m_beat; }
    void clear() { *this = BeatTracker(); }

  private:
    static constexpr int cellsPerSecond = 100;
    static constexpr int cells = 10 * cellsPerSecond; // the seconds that count

    void setRate(double rate);
    void analyseFrame(const float *samples, double time);
    void advanceTo(long long cell);
    void findBeat();
    double findTime(double period) const;

    double m_rate = 0;
    int m_size = 0; // samples of a frame, a power of 2
    std::vector<float> m_window;
    std::vector<int> m_band; // of each frequency, -1 for none

    std::vector<float> m_samples; // not analysed yet, less than a frame
    double m_begin = 0;           // time of the first of them
    std::vector<double> m_levels; // of the bands in the last frame
    double m_loudness = 0;        // over the last seconds
    double m_last = -1;           // time of the last frame, -1 without one
    double m_heard = -1;          // time of the last frame that was not silent

    // How strongly the sound rises in each hundredth of a second. The last cell is the one of m_cell
    std::vector<double> m_change = std::vector<double>(cells);
    std::vector<double> m_bass = std::vector<double>(cells);
    long long m_cell = -1;
    int m_filled = 0;    // cells since the start
    int m_untilNext = 0; // cells until the beat is looked for again
    std::vector<double> m_found; // the last that fitted best, in bpm
    int m_others = 0;            // of them in a row the same beat, but not the one that was sure
    double m_sureBpm = 0;        // the last beat that was sure
    double m_sureAt = -1e9;
    MusicalBeat m_beat;
};

#endif // MOBEATZ_BEATTRACKER_H
