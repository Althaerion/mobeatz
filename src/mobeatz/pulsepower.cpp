#include "pulsepower.h"

#include "trainingfigures.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr double missing = std::numeric_limits<double>::quiet_NaN();
constexpr int slowSwing = 600;       // seconds, slower than this is tiredness and warmth, no answer to the power
constexpr int smoothing = 30;        // of the curves, seconds
constexpr int fewestPairs = 60;      // seconds with power and pulse, else there is nothing to draw
constexpr double leastSwing = 0.05;  // of the average power, less is no change of the load
constexpr double leastMatch = 0.5;   // correlation
constexpr int widestPeak = 75;       // seconds in which the correlation is nearly the highest
constexpr int powerRange = 10;       // W to both sides
constexpr int secondsAtPower = 120;
constexpr int secondsOnEachSide = 30;
constexpr int mostPoints = 400;      // of a curve, a phone has to draw it
constexpr int bandStep = 5;          // W
constexpr int secondsInBand = 30;    // in one step

/** In every second the average of the ones around it, NaN if more than half of them are missing. */
QVector<double> smoothed(const QVector<double> &course, int seconds) {
    QVector<double> sums(course.size() + 1), counts(course.size() + 1);
    for (int i = 0; i < course.size(); i++) {
        const bool there = !std::isnan(course.at(i));
        sums[i + 1] = sums.at(i) + (there ? course.at(i) : 0);
        counts[i + 1] = counts.at(i) + there;
    }
    QVector<double> smoothed(course.size(), missing);
    for (int i = 0; i < course.size(); i++) {
        const int from = qMax(0, i - seconds / 2), to = qMin(course.size(), i + (seconds + 1) / 2);
        const double count = counts.at(to) - counts.at(from);
        if (count > 0 && count * 2 >= to - from)
            smoothed[i] = (sums.at(to) - sums.at(from)) / count;
    }
    return smoothed;
}

/** Only the changes from minute to minute. */
QVector<double> quickChanges(const QVector<double> &course) {
    QVector<double> quick = smoothed(course, 10);
    const QVector<double> slow = smoothed(course, slowSwing);
    for (int i = 0; i < quick.size(); i++)
        quick[i] -= slow.at(i);
    return quick;
}

/** How well the pulse this many seconds later follows the power, -1 to 1. NaN if there is too little of both. */
double match(const QVector<double> &power, const QVector<double> &heart, int from, int delay) {
    double x = 0, y = 0, xx = 0, yy = 0, xy = 0;
    int count = 0;
    for (int i = from; i + delay < heart.size(); i++) {
        const double a = power.at(i), b = heart.at(i + delay);
        if (std::isnan(a) || std::isnan(b))
            continue;
        x += a, y += b, xx += a * a, yy += b * b, xy += a * b;
        count++;
    }
    if (count < slowSwing)
        return missing;
    const double spread = (xx - x * x / count) * (yy - y * y / count);
    return spread > 1e-6 ? (xy - x * y / count) / std::sqrt(spread) : missing;
}

} // namespace

double PulseByPower::at(int watts) const {
    Pulse all;
    int below = 0, above = 0;
    for (auto one = pulses.cbegin(); one != pulses.cend(); ++one) {
        const double off = one.key() * factor - watts;
        if (qAbs(off) > powerRange)
            continue;
        all.seconds += one->seconds;
        all.beats += one->beats;
        below += off <= 0 ? one->seconds : 0;
        above += off >= 0 ? one->seconds : 0;
    }
    const bool reached = all.seconds >= secondsAtPower && below >= secondsOnEachSide && above >= secondsOnEachSide;
    return reached ? all.beats / all.seconds : missing;
}

PulsePower::PulsePower(const Training &training) {
    const int seconds = qMin(training.power.size(), training.heart.size());
    const int middle = (TrainingFigures::warmingUp + seconds) / 2;
    int middleAt = 0, pause = 0;
    for (int second = 0; second < seconds; second++) {
        for (; pause < training.info.pauses.size() && training.info.pauses.at(pause).second <= second; pause++) {
            // More would change nothing, nothing looks further than this
            const int gap = qBound(0, training.info.pauses.at(pause).duration, longestDelay + slowSwing);
            m_power.insert(m_power.size(), gap, missing);
            m_heart.insert(m_heart.size(), gap, missing);
        }
        if (second == TrainingFigures::warmingUp)
            m_warm = m_power.size();
        if (second == middle)
            middleAt = m_power.size();
        m_power.append(training.power.at(second));
        const double heart = training.heart.at(second);
        m_heart.append(heart > 0 ? heart : missing);
    }
    if (seconds <= TrainingFigures::warmingUp)
        m_warm = m_power.size();

    const Pairs measured = pairs(0, 0);
    const auto there = [](double value) { return !std::isnan(value); };
    if (std::count_if(measured.power.cbegin(), measured.power.cend(), there) < fewestPairs)
        return;
    findDelay(seconds);
    const Pairs moved = pairs(m_delay, m_warm);
    if (seconds >= shortest)
        findDrop(moved, middleAt);
    m_byPower.factor = training.info.powerFactor;
    for (int i = 0; i < moved.power.size(); i++) {
        if (std::isnan(moved.power.at(i)))
            continue;
        PulseByPower::Pulse &pulse = m_byPower.pulses[qRound(moved.power.at(i) / m_byPower.factor)];
        pulse.seconds++;
        pulse.beats += moved.heart.at(i);
    }
}

// Averaged over the same seconds, else a dropout of the pulse would move the point
PulsePower::Pairs PulsePower::pairs(int delay, int from) const {
    Pairs pairs{QVector<double>(m_power.size(), missing), QVector<double>(m_power.size(), missing)};
    for (int i = from; i + delay < m_power.size(); i++) {
        if (m_power.at(i) > 0 && !std::isnan(m_heart.at(i + delay))) {
            pairs.power[i] = m_power.at(i);
            pairs.heart[i] = m_heart.at(i + delay);
        }
    }
    pairs.power = smoothed(pairs.power, smoothing);
    pairs.heart = smoothed(pairs.heart, smoothing);
    return pairs;
}

void PulsePower::findDelay(int seconds) {
    m_doubt = TooShort;
    if (seconds < shortest)
        return;
    const QVector<double> power = quickChanges(m_power), heart = quickChanges(m_heart);
    double sum = 0, squares = 0, swing = 0;
    int count = 0;
    for (int i = m_warm; i < power.size(); i++) {
        if (std::isnan(power.at(i)) || std::isnan(m_power.at(i)))
            continue;
        sum += m_power.at(i);
        swing += power.at(i);
        squares += power.at(i) * power.at(i);
        count++;
    }
    m_doubt = TooSteady;
    if (!count || std::sqrt(qMax(0.0, squares / count - swing * swing / count / count)) < leastSwing * sum / count)
        return;

    m_doubt = Unclear;
    QVector<double> matches;
    int best = 0;
    for (int delay = 0; delay <= longestDelay; delay++) {
        matches.append(match(power, heart, m_warm, delay));
        if (!(matches.at(delay) <= matches.at(best)))
            best = delay;
    }
    // Not at the end of the range, and no other peak that is nearly as high
    if (!(matches.at(best) >= leastMatch) || best == 0 || best == longestDelay)
        return;
    const auto nearly = [&matches, best](int delay) { return matches.at(delay) >= 0.9 * matches.at(best); };
    int first = best, last = best;
    while (first > 0 && nearly(first - 1))
        first--;
    while (last < longestDelay && nearly(last + 1))
        last++;
    for (int delay = 0; delay <= longestDelay; delay++)
        if ((delay < first || delay > last) && nearly(delay))
            return;
    if (last - first > widestPeak)
        return;
    m_delay = best;
    m_doubt = None;
}

void PulsePower::findDrop(const Pairs &pairs, int middle) {
    const auto efficiency = [&pairs, this](int from, int to) {
        double watts = 0, beats = 0;
        int count = 0, possible = 0;
        for (int i = from; i < to; i++) {
            possible += !std::isnan(m_power.at(i));
            if (std::isnan(pairs.power.at(i)))
                continue;
            watts += pairs.power.at(i);
            beats += pairs.heart.at(i);
            count++;
        }
        return count > 0 && count * 2 >= possible ? watts / beats : missing;
    };
    m_drop = (1 - efficiency(middle, pairs.power.size()) / efficiency(m_warm, middle)) * 100;
}

QVariantMap PulsePower::thinned(const Pairs &pairs) {
    const int step = qMax(1, (pairs.power.size() + mostPoints - 1) / mostPoints);
    return {{QStringLiteral("watts"), Training::condensed(pairs.power, step, true)},
            {QStringLiteral("pulses"), Training::condensed(pairs.heart, step, true)}};
}

QVariantList PulsePower::band(const Pairs &pairs) {
    QMap<int, QVector<double>> steps;
    for (int i = 0; i < pairs.power.size(); i++)
        if (!std::isnan(pairs.power.at(i)))
            steps[qRound(pairs.power.at(i) / bandStep)].append(pairs.heart.at(i));
    QVariantList band;
    for (auto step = steps.begin(); step != steps.end(); ++step) {
        QVector<double> &pulses = step.value();
        if (pulses.size() < secondsInBand)
            continue;
        std::sort(pulses.begin(), pulses.end());
        const auto at = [&pulses](double part) { return pulses.at(qRound(part * (pulses.size() - 1))); };
        band.append(QVariantMap{{QStringLiteral("watts"), step.key() * bandStep},
                                {QStringLiteral("low"), at(0.1)},
                                {QStringLiteral("middle"), at(0.5)},
                                {QStringLiteral("high"), at(0.9)}});
    }
    return band;
}

QVariantMap PulsePower::toVariant() const {
    if (m_doubt == NoValues)
        return {};
    const Pairs moved = pairs(m_delay, m_warm);
    return {{QStringLiteral("seconds"), m_power.size()},
            {QStringLiteral("delay"), delay()},
            {QStringLiteral("doubt"), int(m_doubt)},
            {QStringLiteral("usedDelay"), m_delay},
            {QStringLiteral("drop"), m_drop},
            {QStringLiteral("pulseAtPower"), m_byPower.at(atWatts)},
            {QStringLiteral("band"), band(moved)},
            {QStringLiteral("moved"), thinned(moved)},
            {QStringLiteral("loops"), thinned(pairs(0, 0))}};
}
