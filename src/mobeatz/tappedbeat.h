#ifndef MOBEATZ_TAPPEDBEAT_H
#define MOBEATZ_TAPPEDBEAT_H

#include "beattracker.h"

#include <QVector>

/** The beat of the music, tapped along by the person. */
class TappedBeat {
  public:
    static constexpr int needed = 4; ///< Taps until there is a beat

    /** time in s, on any clock that only goes forward. */
    void tap(double time);
    /** The last beat stays until there are enough taps for another one. */
    const MusicalBeat &beat() const { return m_beat; }
    /** Taps in this row, a pause or another beat begins a new one. */
    int count() const { return m_taps.size(); }

  private:
    QVector<double> m_taps;
    MusicalBeat m_beat;
};

#endif // MOBEATZ_TAPPEDBEAT_H
