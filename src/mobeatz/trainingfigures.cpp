#include "trainingfigures.h"

#include "heartzones.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

namespace {

constexpr double missing = std::numeric_limits<double>::quiet_NaN();
constexpr int minuteBefore = 60;   // the pulse follows the power about half a minute later, the middle of this minute
constexpr int pulseRange = 3;      // bpm to both sides
constexpr int secondsAtPulse = 120;

/** Sum and number of the values in a window that moves over a course. */
class Window {
  public:
    explicit Window(const QVector<double> &course, int seconds) : m_course(course), m_seconds(seconds) {}
    /** The next second enters, call it for every second. */
    void moveTo(int second) {
        change(second, 1);
        change(second - m_seconds, -1);
    }
    int count() const { return m_count; }
    double average() const { return m_count ? m_sum / m_count : missing; }

  private:
    void change(int second, int sign) {
        if (second < 0 || std::isnan(m_course.at(second)))
            return;
        m_sum += sign * m_course.at(second);
        m_count += sign;
    }
    const QVector<double> &m_course;
    int m_seconds;
    double m_sum = 0;
    int m_count = 0;
};

/** Highest average over this many seconds between two pauses. */
double bestWithoutPause(const Training &training, int seconds) {
    double best = missing;
    int from = 0;
    const auto look = [&](int to) {
        const double value = TrainingFigures::best(training.power.mid(from, qMax(0, to - from)), seconds);
        if (!std::isnan(value) && !(value <= best))
            best = value;
        from = to;
    };
    for (const TrainingInfo::Pause &pause : training.info.pauses)
        look(qBound(from, pause.second, training.power.size()));
    look(training.power.size());
    return best;
}

// NaN is no number in JSON
void put(QJsonObject &json, const char *key, double value) {
    if (!std::isnan(value))
        json[QLatin1String(key)] = value;
}

} // namespace

TrainingFigures TrainingFigures::of(const Training &training) {
    TrainingFigures figures;
    for (int zone = 1; zone <= 5; zone++)
        figures.zoneSeconds[zone - 1] = training.zoneSeconds(zone);
    figures.best5 = best(training.power, 300);
    figures.best20 = best(training.power, 1200);
    if (training.cycling)
        figures.bikeBest20 = bestWithoutPause(training, 1200);

    Window minute(training.power, minuteBefore);
    for (int second = 0; second < qMin(training.power.size(), training.heart.size()); second++) {
        minute.moveTo(second);
        const double heart = training.heart.at(second);
        if (second < warmingUp || !(heart > 0) || minute.count() < minuteBefore * 3 / 4)
            continue;
        Pulse &pulse = figures.pulses[qRound(heart)];
        pulse.seconds++;
        pulse.watts += minute.average();
    }
    const PulsePower curve(training);
    figures.efficiencyDrop = curve.drop();
    figures.pulseByPower = curve.byPower();
    return figures;
}

double TrainingFigures::averageZone() const {
    double sum = 0;
    int seconds = 0;
    for (int i = 0; i < zoneSeconds.size(); i++) {
        sum += (i + 1) * zoneSeconds.at(i);
        seconds += zoneSeconds.at(i);
    }
    return seconds ? sum / seconds : missing;
}

double TrainingFigures::powerAt(int pulse) const {
    Pulse all;
    for (auto one = pulses.lowerBound(pulse - pulseRange); one != pulses.cend() && one.key() <= pulse + pulseRange; ++one) {
        all.seconds += one->seconds;
        all.watts += one->watts;
    }
    return all.seconds >= secondsAtPulse ? all.watts / all.seconds : missing;
}

void TrainingFigures::scale(double powerFactor) {
    best5 *= powerFactor;
    best20 *= powerFactor;
    bikeBest20 *= powerFactor;
    for (Pulse &pulse : pulses)
        pulse.watts *= powerFactor;
    pulseByPower.factor *= powerFactor;
}

QString TrainingFigures::toString() const {
    QJsonObject json;
    QJsonArray zones;
    for (const int seconds : zoneSeconds)
        zones.append(seconds);
    json[QStringLiteral("zones")] = zones;
    put(json, "best5", best5);
    put(json, "best20", best20);
    put(json, "bike20", bikeBest20);
    QJsonArray all; // bpm, seconds, watts, bpm ...
    for (auto pulse = pulses.cbegin(); pulse != pulses.cend(); ++pulse) {
        all.append(pulse.key());
        all.append(pulse->seconds);
        all.append(qRound(pulse->watts));
    }
    json[QStringLiteral("pulses")] = all;
    put(json, "drop", efficiencyDrop);
    QJsonArray powers; // W, seconds, beats, W ...
    for (auto pulse = pulseByPower.pulses.cbegin(); pulse != pulseByPower.pulses.cend(); ++pulse) {
        powers.append(pulse.key());
        powers.append(pulse->seconds);
        powers.append(qRound(pulse->beats));
    }
    json[QStringLiteral("powers")] = powers;
    return QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact));
}

TrainingFigures TrainingFigures::fromString(const QString &text) {
    const QJsonObject json = QJsonDocument::fromJson(text.toUtf8()).object();
    TrainingFigures figures;
    const QJsonArray zones = json[QStringLiteral("zones")].toArray();
    for (int i = 0; i < figures.zoneSeconds.size(); i++)
        figures.zoneSeconds[i] = zones.at(i).toInt();
    figures.best5 = json[QStringLiteral("best5")].toDouble(missing);
    figures.best20 = json[QStringLiteral("best20")].toDouble(missing);
    figures.bikeBest20 = json[QStringLiteral("bike20")].toDouble(missing);
    const QJsonArray all = json[QStringLiteral("pulses")].toArray();
    for (int i = 0; i + 2 < all.size(); i += 3)
        figures.pulses[all.at(i).toInt()] = {all.at(i + 1).toInt(), all.at(i + 2).toDouble()};
    figures.efficiencyDrop = json[QStringLiteral("drop")].toDouble(missing);
    const QJsonArray powers = json[QStringLiteral("powers")].toArray();
    for (int i = 0; i + 2 < powers.size(); i += 3)
        figures.pulseByPower.pulses[powers.at(i).toInt()] = {powers.at(i + 1).toInt(), powers.at(i + 2).toDouble()};
    return figures;
}

double TrainingFigures::best(const QVector<double> &course, int seconds) {
    double best = missing;
    Window window(course, seconds);
    for (int second = 0; second < course.size(); second++) {
        window.moveTo(second);
        if (second >= seconds - 1 && window.count() * 10 >= seconds * 9 && !(window.average() <= best))
            best = window.average();
    }
    return best;
}

QVector<double> TrainingFigures::smoothed(const QVector<double> &course, int seconds) {
    QVector<double> smoothed;
    smoothed.reserve(course.size());
    Window window(course, seconds);
    for (int second = 0; second < course.size(); second++) {
        window.moveTo(second);
        smoothed.append(std::isnan(course.at(second)) ? missing : window.average());
    }
    return smoothed;
}
