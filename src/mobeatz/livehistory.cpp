#include "livehistory.h"

#include <QtMath>
#include <cmath>
#include <limits>

namespace {
constexpr float missing = std::numeric_limits<float>::quiet_NaN();
}

void LiveHistory::append(int second, const QHash<QString, double> &values) {
    if (second < m_seconds)
        return;
    for (auto value = values.cbegin(); value != values.cend(); ++value) {
        QVector<float> &all = m_values[value.key()];
        if (all.size() < m_seconds) // first seen in the middle of the training
            all.insert(all.size(), m_seconds - all.size(), missing);
        const float now = float(value.value());
        const float last = all.isEmpty() ? missing : all.last();
        const int delay = second - m_seconds + 1;
        for (int i = 1; i < delay; i++) // NaN on either side stays NaN
            all.append(delay <= maximumDelay ? last + (now - last) * i / delay : missing);
        all.append(now);
        if (now > m_highest.value(value.key()))
            m_highest[value.key()] = now;
    }
    m_seconds = second + 1;
}

void LiveHistory::clear() {
    m_values.clear();
    m_highest.clear();
    m_seconds = 0;
}

void LiveHistory::cut(int second) {
    if (second >= m_seconds)
        return;
    m_highest.clear();
    for (auto values = m_values.begin(); values != m_values.end(); ++values) {
        values->resize(qMin(second, values->size()));
        for (const float value : qAsConst(*values))
            if (value > m_highest.value(values.key()))
                m_highest[values.key()] = value;
    }
    m_seconds = second;
}

QVector<QPointF> LiveHistory::series(const QString &metric, double from, double to, int maximumPoints) const {
    const auto values = m_values.constFind(metric);
    QVector<QPointF> points;
    if (values == m_values.constEnd())
        return points;
    const int first = qMax(0, qFloor(from));
    const int last = qMin(values->size() - 1, qFloor(to));
    // Powers of two and groups counted from the start of the training: the points rarely change their place.
    // Two points of the budget go to the group cut at the start and to the latest value.
    int step = 1;
    while (last - first + 1 > (step == 1 ? maximumPoints : (maximumPoints - 2) * step))
        step *= 2;
    for (int start = first / step * step; start <= last; start += step) {
        double sum = 0;
        int count = 0;
        const int end = qMin(start + step - 1, last);
        for (int i = start; i <= end; i++) {
            if (!std::isnan(values->at(i))) {
                sum += values->at(i);
                count++;
            }
        }
        points.append(QPointF((start + end) / 2.0, count ? sum / count : qQNaN()));
    }
    if (step > 1 && last >= first && points.last().x() < last)
        points.append(QPointF(last, values->at(last)));
    return points;
}

bool LiveHistory::interrupted(int from, int to) const {
    const QVector<float> power = m_values.value(QStringLiteral("power"));
    const QVector<float> heart = m_values.value(QStringLiteral("heart"));
    int missingInARow = 0;
    for (int i = qMax(0, from); i <= to; i++) {
        const bool there = i < power.size() && i < heart.size() && power.at(i) > 0 && heart.at(i) > 0;
        missingInARow = there ? 0 : missingInARow + 1;
        if (missingInARow > maximumDelay)
            return true;
    }
    return false;
}

double LiveHistory::highest(const QString &metric) const { return m_highest.value(metric); }

double LiveHistory::average(const QString &metric, int lastSeconds, int until) const {
    const int end = until < 0 ? m_seconds : until;
    const QVector<float> values = m_values.value(metric);
    double sum = 0;
    int count = 0;
    for (int i = qMax(0, end - lastSeconds); i < qMin(end, values.size()); i++) {
        if (!std::isnan(values.at(i))) {
            sum += values.at(i);
            count++;
        }
    }
    return count ? sum / count : qQNaN();
}

double LiveHistory::trainedAverage(const QString &metric) const {
    double sum = 0;
    int count = 0;
    for (const float value : m_values.value(metric)) {
        if (value > 0) {
            sum += value;
            count++;
        }
    }
    return count ? sum / count : qQNaN();
}
