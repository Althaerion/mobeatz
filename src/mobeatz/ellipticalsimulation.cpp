#include "ellipticalsimulation.h"

#include <cmath>

namespace {

struct Section {
    int seconds;
    double cadence;
    double resistance;
};

const Section program[] = {{300, 62, 6}, {120, 78, 14}, {120, 62, 7}, {120, 78, 14}, {120, 62, 7},  {120, 78, 14},
                           {120, 62, 7}, {120, 78, 14}, {120, 62, 7}, {120, 78, 14}, {120, 62, 7}, {300, 62, 5}};
constexpr int sections = sizeof(program) / sizeof(program[0]);

} // namespace

void EllipticalSimulation::restart() {
    m_seed = 7;
    m_second = 0;
    m_section = 0;
    m_resistance = program[0].resistance;
    m_commanded = false;
    m_drift = 0;
    m_effort = 60;
    m_power = 0;
    m_cadence = 0;
    m_heart = 88;
}

// -0.5 to 0.5, the same sequence on every run
double EllipticalSimulation::noise() {
    m_seed = quint32(quint64(m_seed) * 16807 % 2147483647);
    return m_seed / 2147483647.0 - 0.5;
}

void EllipticalSimulation::advance(bool paused) {
    if (paused) {
        m_effort = m_power = m_cadence = 0;
    } else {
        int end = 0;
        for (int i = 0; i <= m_section; i++)
            end += program[i].seconds;
        if (m_second >= end) {
            m_section++;
            if (m_section == sections) {
                m_section = 0;
                m_second = 0;
            }
            if (!m_commanded)
                m_resistance = program[m_section].resistance;
        }
        m_second++;

        m_drift = m_drift * 0.92 + noise() * 5;
        // Watts per rpm, from the sections of the prototype: 62 rpm at level 6 are 105 W, 78 rpm at 14 are 226 W
        const double cadence = m_evenCadence > 0 ? m_evenCadence : program[m_section].cadence;
        const double target = cadence * (0.8 + 0.15 * m_resistance);
        m_effort += (target - m_effort) * 0.13;
        m_power = qMax(0.0, m_effort + m_drift + 3 * std::sin(m_second / 9.0));
        m_cadence = cadence + m_drift * 0.5 + 2 * std::sin(m_second / 13.0);
    }
    const double heartTarget = 95 + (m_power - 60) * 0.42 + qMin(5.0, m_second / 360.0);
    // It calms down slower than it follows the power: by 20 to 45 beats in the first minute
    m_heart += (heartTarget - m_heart) / (paused ? 2.5 * m_pulseDelay : m_pulseDelay);
    m_sway = m_evenCadence > 0 ? 0.8 * std::sin(m_second / 7.0) : 0;
}
