#include "pulseforecast.h"

#include "livestate.h"
#include "resistancecontrol.h"

#include <QPointF>
#include <QSettings>

#include <cmath>

namespace {
const QString placeKey = QStringLiteral("mobeatz/pulse_forecast");
const QStringList places{QStringLiteral("bar"), QStringLiteral("strip"), QStringLiteral("off")}; // the first is the preset
constexpr int step = 9;        // s between two points of the way
constexpr int points = 120;    // of the course
constexpr double axisSpeed = 0.25;
} // namespace

QString PulseForecast::place() const {
    const QString stored = QSettings().value(placeKey).toString();
    return places.contains(stored) ? stored : places.constFirst();
}

void PulseForecast::setPlace(const QString &place) {
    if (place == this->place() || !places.contains(place))
        return;
    QSettings().setValue(placeKey, place);
    emit placeChanged();
}

int PulseForecast::side() const {
    return m_landing == 0 || qAbs(m_landing - m_target) <= m_window ? 0 : m_landing > m_target ? 1 : -1;
}

QString PulseForecast::description() const {
    QString all = QStringLiteral("Pulsvorhersage: ");
    if (m_way.isEmpty()) {
        all += m_hint.isEmpty() ? QStringLiteral("folgt, sobald dein Tritt gleichmäßig ist") : m_hint;
    } else {
        const double off = m_off.constLast().toDouble();
        all += QStringLiteral("in %1 Minuten wahrscheinlich %2 bis %3").arg(on / 60).arg(qRound(m_landing - off)).arg(qRound(m_landing + off));
        if (!m_unchanged.isEmpty())
            all += QStringLiteral(", ohne neue Stufe %1").arg(qRound(m_unchanged.constLast().toPointF().y()));
    }
    return all + QStringLiteral(", Ziel %1").arg(m_target);
}

void PulseForecast::update(const LiveState &live, const PulseControl &control, const PowerControl &power,
                           const ResistanceControl &resistance, qint64 now) {
    const bool active = control.state() == PulseControl::Active, begins = active && !m_active;
    if (active == m_active && (!active || now / 1000 == m_second))
        return;
    m_active = active;
    m_second = now / 1000;
    if (active) {
        look(live, control, power, resistance);
        moveAxis(begins);
    }
    emit changed();
}

void PulseForecast::look(const LiveState &live, const PulseControl &control, const PowerControl &power,
                         const ResistanceControl &resistance) {
    const PulseModel &model = control.model();
    m_notable = control.notable();
    m_target = control.target();
    m_window = control.window();
    m_course.clear();
    const int now = live.history().seconds() - 1; // its latest value
    for (const QPointF &point : live.history().series(QStringLiteral("heart"), now - back, now, points))
        m_course.append(QPointF(point.x() - now, point.y()));

    m_way.clear();
    m_off.clear();
    m_unchanged.clear();
    m_landing = 0;
    const bool pulse = !m_course.isEmpty() && qIsFinite(m_course.constLast().toPointF().y());
    const int reported = resistance.reported(), wanted = resistance.guiding() ? resistance.wanted() : resistance.expected();
    const PowerModel::Prediction then = power.powerOf(wanted), here = power.powerOf(reported);
    const double cadence = power.cadence();
    const bool even = power.pace() != PowerControl::Changing; // else nobody knows how she goes on
    if (pulse && even && power.measures() && qIsFinite(then.power) && qIsFinite(model.ahead(then.power, cadence, on).off)) {
        for (int second = 0; second <= on; second += step) {
            const PulseModel::Ahead ahead = model.ahead(then.power, cadence, second, then.power * then.error);
            m_way.append(QPointF(second, ahead.pulse));
            m_off.append(ahead.off);
            if (wanted != reported && qIsFinite(here.power))
                m_unchanged.append(QPointF(second, model.ahead(here.power, cadence, second).pulse));
        }
        m_landing = qRound(m_way.constLast().toPointF().y());
    }
    m_hint = !even ? QString() : !model.sure() ? QStringLiteral("lernt noch") : m_way.isEmpty() ? QStringLiteral("Vorhersage folgt") : QString();
}

void PulseForecast::moveAxis(bool atOnce) {
    double lowest = m_target - m_window, highest = m_target + m_window;
    const auto include = [&](double pulse) {
        if (qIsFinite(pulse)) {
            lowest = qMin(lowest, pulse);
            highest = qMax(highest, pulse);
        }
    };
    for (const QVariant &point : qAsConst(m_course))
        include(point.toPointF().y());
    for (int i = 0; i < m_way.size(); i++) {
        include(m_way.at(i).toPointF().y() - m_off.at(i).toDouble());
        include(m_way.at(i).toPointF().y() + m_off.at(i).toDouble());
    }
    for (const QVariant &point : qAsConst(m_unchanged))
        include(point.toPointF().y());
    const double margin = (highest - lowest) * 0.08 + 1, share = atOnce ? 1 : axisSpeed;
    m_lowest = qMin(lowest - margin, m_lowest + (lowest - margin - m_lowest) * share); // a range cut off would be a wrong one
    m_highest = qMax(highest + margin, m_highest + (highest + margin - m_highest) * share);
}
