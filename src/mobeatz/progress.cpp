#include "progress.h"

#include "standardtest.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr double smallestChange = 2; // percent or points, less is nothing one could feel

// Student's t for a slope that chance alone gives in one of ten cases, by degrees of freedom (trainings - 2)
double rareSlope(int freedom) {
    static const double t[] = {6.314, 2.920, 2.353, 2.132, 2.015, 1.943, 1.895, 1.860, 1.833, 1.812};
    return t[qBound(1, freedom, 10) - 1];
}

} // namespace

bool Progress::counts(const TrainingInfo &info) { return !info.excluded && !info.simulated; }

bool Progress::comparable(const Entry &a, const Entry &b) {
    return !a.info.kind.isEmpty() && a.info.kind == b.info.kind && similar(a, b);
}

bool Progress::similar(const Entry &a, const Entry &b) {
    const bool otherKind = !a.info.kind.isEmpty() && !b.info.kind.isEmpty() && a.info.kind != b.info.kind;
    if (otherKind || a.info.device != b.info.device)
        return false;
    if (qMin(a.info.seconds, b.info.seconds) * 4 < qMax(a.info.seconds, b.info.seconds) * 3)
        return false;
    const StandardTest::Run testA = StandardTest::Run::fromString(a.info.plan),
                            testB = StandardTest::Run::fromString(b.info.plan);
    if (testA.level > 0 || testB.level > 0)
        return testA.complete() && testB.complete() && StandardTest::difference(a.info, b.info).isEmpty();
    return (!a.info.plan.isEmpty() && a.info.plan == b.info.plan) ||
           qAbs(a.figures.averageZone() - b.figures.averageZone()) <= 0.5; // false for NaN
}

QVector<Progress::Group> Progress::groups(const QVector<Entry> &entries) {
    QVector<Group> groups;
    QVector<bool> grouped(entries.size());
    for (int first = 0; first < entries.size(); first++) {
        if (grouped.at(first) || entries.at(first).info.kind.isEmpty())
            continue;
        Group group{first};
        for (int other = 0; other < entries.size(); other++) {
            if (other != first && comparable(entries.at(first), entries.at(other))) {
                group.append(other);
                grouped[other] = true;
            }
        }
        groups.append(group);
    }
    return groups;
}

Progress::Trend Progress::trend(const QVector<Point> &points, const Scale &scale) {
    Trend trend;
    trend.scale = scale;
    QVector<double> x, y;
    double meanX = 0, meanY = 0;
    for (const Point &point : points) {
        if (std::isnan(point.value))
            continue;
        x.append(point.date.toSecsSinceEpoch() / 86400.0);
        y.append(point.value);
        meanX += x.constLast();
        meanY += point.value;
    }
    trend.count = x.size();
    if (trend.count < neededTrainings)
        return trend;
    meanX /= trend.count;
    meanY /= trend.count;
    const auto ends = std::minmax_element(x.cbegin(), x.cend());
    trend.days = *ends.second - *ends.first;
    if (trend.days < neededDays) {
        trend.state = Trend::TooShort;
        return trend;
    }

    double xx = 0, xy = 0, scatter = 0;
    for (int i = 0; i < x.size(); i++) {
        xx += (x.at(i) - meanX) * (x.at(i) - meanX);
        xy += (x.at(i) - meanX) * (y.at(i) - meanY);
    }
    const double slope = xy / xx;
    for (int i = 0; i < x.size(); i++) {
        const double off = y.at(i) - (meanY + slope * (x.at(i) - meanX));
        scatter += off * off;
    }
    trend.before = meanY + slope * (*ends.first - meanX);
    trend.after = meanY + slope * (*ends.second - meanX);
    const int freedom = trend.count - 2;
    const double error = std::sqrt(scatter / freedom / xx);
    if (qAbs(trend.change()) < smallestChange || qAbs(slope) <= rareSlope(freedom) * error)
        trend.state = Trend::Same;
    else
        trend.state = (slope > 0) != scale.lessIsBetter ? Trend::Better : Trend::Worse;
    return trend;
}

QString Progress::statement(const QString &name, const Trend &trend) {
    if (trend.state == Trend::TooFew)
        return QStringLiteral("%1: noch zu wenige vergleichbare Trainings, %2 von mindestens %3")
            .arg(name).arg(trend.count).arg(neededTrainings);
    if (trend.state == Trend::TooShort)
        return QStringLiteral("%1: die Trainings liegen noch zu dicht beieinander, %2 von mindestens %3 Tagen")
            .arg(name).arg(int(trend.days)).arg(neededDays);
    const QString time = trend.days < 14 ? QStringLiteral("%1 Tagen").arg(qRound(trend.days))
                                         : QStringLiteral("%1 Wochen").arg(qRound(trend.days / 7));
    if (trend.state == Trend::Same)
        return QStringLiteral("%1 etwa gleich in %2").arg(name, time);
    const double change = trend.change();
    return QStringLiteral("%1 %2%3 %4 in %5")
        .arg(name, change > 0 ? QStringLiteral("+") : QStringLiteral("−"), QString::number(qRound(qAbs(change))),
             trend.scale.unit.isEmpty() ? QStringLiteral("%") : trend.scale.unit, time);
}
