#include "bikesimulation.h"

#include <cmath>

namespace {

struct Section {
    int seconds;
    double cadence;
    double level;
};

// Between 80 and 280 W: all colours from an FTP of about 150 to 250 W
const Section program[] = {{240, 85, 20}, {180, 90, 28}, {120, 70, 44}, {120, 90, 24}, {120, 95, 36}, {120, 85, 22},
                           {180, 65, 52}, {120, 90, 24}, {60, 105, 36}, {60, 85, 20},  {60, 105, 36}, {60, 85, 20},
                           {180, 80, 40}, {180, 85, 18}};
constexpr int sections = sizeof(program) / sizeof(program[0]);

} // namespace

// Through two points of an IC6: level 31 at 91 rpm 160 W, 36 at 96 rpm 216 W. The square of the cadence, as eddy
// currents brake, and the little that level 0 needs are assumptions.
double BikeSimulation::powerAt(double level, double cadence) {
    return cadence * cadence * (0.002 + 0.000129 * std::pow(level, 1.427));
}

void BikeSimulation::restart() {
    m_seed = 7;
    m_second = 0;
    m_section = 0;
    m_level = program[0].level;
    m_byHand = false;
    m_drift = 0;
    m_cadence = 0;
    m_power = 0;
    m_heart = 88;
}

void BikeSimulation::setLevel(double level) {
    m_level = qBound(0.0, level, 100.0);
    m_byHand = true;
}

// -0.5 to 0.5, the same sequence on every run
double BikeSimulation::noise() {
    m_seed = quint32(quint64(m_seed) * 16807 % 2147483647);
    return m_seed / 2147483647.0 - 0.5;
}

void BikeSimulation::advance(bool paused) {
    if (paused) {
        m_cadence = m_power = 0;
    } else {
        if (m_second >= program[m_section].seconds) {
            m_section = (m_section + 1) % sections;
            m_second = 0;
            if (!m_byHand)
                m_level = program[m_section].level;
        }
        m_second++;
        m_drift = m_drift * 0.9 + noise();
        const double wanted = (m_evenCadence > 0 ? m_evenCadence : program[m_section].cadence) + m_drift;
        m_cadence += (wanted - m_cadence) * 0.3; // the flywheel is heavy
        m_power = powerAt(m_level, m_cadence);
    }
    const double heartTarget = paused ? 75 : 85 + m_power * 0.35;
    // It calms down slower than it follows the power
    m_heart += (heartTarget - m_heart) / (paused ? 2.5 * m_pulseDelay : m_pulseDelay);
}
