#include "tappedbeat.h"

#include <algorithm>
#include <cmath>

void TappedBeat::tap(double time) {
    constexpr double longest = 2.5, shortest = 0.2; // s between two beats: 24 to 300 a minute
    if (!m_taps.isEmpty()) {
        const double passed = time - m_taps.last();
        if (passed < shortest)
            return; // a finger that bounced
        const double before = m_taps.size() > 1 ? (m_taps.last() - m_taps.first()) / (m_taps.size() - 1) : passed;
        if (passed > longest)
            m_taps.clear();
        else if (std::abs(passed / before - 1) > 0.25)
            m_taps = {m_taps.last()}; // another beat
    }
    m_taps.append(time);
    if (m_taps.size() > 16)
        m_taps.removeFirst();
    const int count = m_taps.size();
    if (count < needed)
        return;

    // The line through all taps: single ones may be early or late
    const double middle = (count - 1) / 2.0;
    double mean = 0, along = 0, squares = 0;
    for (int i = 0; i < count; i++) {
        mean += m_taps[i] / count;
        squares += (i - middle) * (i - middle);
    }
    for (int i = 0; i < count; i++)
        along += (i - middle) * (m_taps[i] - mean);
    const double period = along / squares;
    double error = 0;
    for (int i = 0; i < count; i++)
        error += std::pow(m_taps[i] - mean - (i - middle) * period, 2) / count;
    m_beat.bpm = 60 / period;
    m_beat.time = mean + middle * period;
    m_beat.confidence = std::max(0.0, 1 - 4 * std::sqrt(error) / period);
}
