#ifndef MOBEATZ_BODY_H
#define MOBEATZ_BODY_H

#include <QVector>

#include <cmath>

/**
 * A heart that answers to exertion, for the tests of the control by the pulse. On purpose not the formula the app
 * reckons with: the power and the moving of the legs (which grows faster than the cadence) are a share of what the
 * person can do, the pulse flattens towards the maximum, it rises faster than it falls, and it creeps up while she
 * tires, more with more exertion.
 */
struct Body {
    const char *name;
    double capacity; // W she can do for some minutes
    double legs;     // W it costs her to move the legs at 100 rpm
    int dead;        // s until the pulse begins to answer,
    double up, down; // and the time constants with which it does
    double tiring;   // bpm at most

    static constexpr double rest = 60, range = 125; // bpm

    /** Where the pulse goes, without tiring. */
    double settled(double power, double cadence) const {
        const double share = (power + legs * std::pow(cadence / 100, 2.5)) / capacity;
        return rest + range * (1 - std::exp(-1.35 * share)) / (1 - std::exp(-1.35));
    }
    /** W for this pulse. */
    double powerFor(double pulse, double cadence) const {
        const double share = -std::log(1 - (pulse - rest) / range * (1 - std::exp(-1.35))) / 1.35;
        return share * capacity - legs * std::pow(cadence / 100, 2.5);
    }
};

/** The body on its way, second by second. */
class Heart {
  public:
    explicit Heart(const Body &body) : m_body(body) {}
    double second(double power, double cadence) {
        m_waiting.append(m_body.settled(power, cadence));
        const double goal = m_waiting.size() > m_body.dead ? m_waiting.takeFirst() : Body::rest;
        m_tired += (m_body.tiring * (goal - Body::rest) / 85 - m_tired) / 1200;
        m_pulse += (goal - m_pulse) / (goal > m_pulse ? m_body.up : m_body.down);
        return pulse();
    }
    double pulse() const { return m_pulse + m_tired; }

  private:
    Body m_body;
    QVector<double> m_waiting;
    double m_pulse = Body::rest, m_tired = 0;
};

#endif // MOBEATZ_BODY_H
