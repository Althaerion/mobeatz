#include "templatestate.h"

#include "livestate.h"

bool TemplateState::load(const Training &training) {
    if (!training.isValid() || training.info.id.isEmpty())
        return false;
    m_course.clear();
    for (int i = 0; i < training.power.size(); i++)
        m_course.append(i, {{QStringLiteral("power"), training.power.at(i)},
                            {QStringLiteral("heart"), training.heart.at(i)},
                            {QStringLiteral("cadence"), training.cadence.at(i)},
                            {QStringLiteral("resistance"), training.resistance.at(i)}});
    if (training.info.id != m_info.id)
        m_used = false;
    m_info = training.info;
    emit changed();
    return true;
}

void TemplateState::clear() {
    if (!active())
        return;
    m_info = TrainingInfo();
    m_course.clear();
    m_used = false;
    emit changed();
}

QVariantList TemplateState::series(const QString &metric, double from, double to, int maximumPoints) const {
    QVariantList points;
    for (const QPointF &point : m_course.series(metric, from, to, maximumPoints))
        points.append(point);
    return points;
}

double TemplateState::average(const LiveState &live, const char *metric, int lastSeconds) const {
    const int now = live.history().seconds(); // 1 at the second 0
    return now <= seconds() ? m_course.average(QLatin1String(metric), lastSeconds, now) : qQNaN();
}

double TemplateState::powerGap(const LiveState &live) const {
    return live.history().average(QStringLiteral("power"), 10) - average(live, "power", 10);
}

double TemplateState::efficiencyGap(const LiveState &live) const {
    const double then = average(live, "power", 30) / average(live, "heart", 30);
    const double now = live.history().average(QStringLiteral("power"), 30) /
                       live.history().average(QStringLiteral("heart"), 30);
    return then > 0 ? (now / then - 1) * 100 : qQNaN();
}

void TemplateState::update(const LiveState &live) {
    if (active() && live.running())
        m_used = true;
}
