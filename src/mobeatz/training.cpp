#include "training.h"

#include "fit_decode.hpp"
#include "heartzones.h"
#include "qfit.h"

#include <QFile>
#include <QLocale>
#include <QtDebug>
#include <cmath>
#include <sstream>

namespace {

constexpr double missing = std::numeric_limits<double>::quiet_NaN();
constexpr int longestTraining = 24 * 3600;

// 0 is no value, the highest number of the field is how FIT says that it is missing
double measured(int value, int invalid) { return value > 0 && value != invalid ? value : missing; }

// The decoder reads what it finds in an incomplete file, and throws or not
bool isComplete(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray content = file.readAll();
    std::istringstream stream(std::string(content.constData(), size_t(content.size())));
    return fit::Decode().CheckIntegrity(stream);
}

// Empty if it is broken, incomplete or without records
QList<SessionLine> open(const QString &file, FIT_SPORT *sport) {
    QList<SessionLine> lines;
    try {
        if (isComplete(file))
            qfit::open(file, &lines, sport);
    } catch (const std::exception &error) {
        qWarning() << "training not readable" << file << error.what();
        lines.clear();
    }
    return lines;
}

int secondsOf(const QList<SessionLine> &lines) {
    return int(qBound<qint64>(0, lines.constFirst().time.secsTo(lines.constLast().time), longestTraining)) + 1;
}

} // namespace

QString TrainingInfo::title() const {
    if (!name.isEmpty())
        return name;
    return QLocale(QLocale::German).toString(start.toLocalTime(), QStringLiteral("'Training vom' d. MMMM yyyy, HH:mm"));
}

QDateTime TrainingInfo::end() const {
    qint64 passed = seconds;
    for (const Pause &pause : pauses)
        passed += pause.duration;
    return start.addSecs(passed);
}

QString TrainingInfo::idOf(const QDateTime &start) {
    return start.toUTC().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
}

int Training::zoneSeconds(int zone) const {
    int seconds = 0;
    for (const double value : heart)
        seconds += HeartZones::zoneOf(value, info.zoneLimits) == zone;
    return zone > 0 ? seconds : 0;
}

bool Training::hasTenfoldLevels() const {
    if (cycling)
        return false;
    for (const double level : resistance)
        if (!std::isnan(level) && qRound(level) % 10 != 0)
            return false;
    return highest(resistance) > 25;
}

// As the live averages of QZ: seconds without pedaling do not count
double Training::average(const QVector<double> &course) {
    double sum = 0;
    int count = 0;
    for (const double value : course) {
        if (value > 0) {
            sum += value;
            count++;
        }
    }
    return count ? sum / count : missing;
}

double Training::highest(const QVector<double> &course) {
    double highest = missing;
    for (const double value : course)
        if (value > 0 && !(value <= highest))
            highest = value;
    return highest;
}

QVariantList Training::condensed(const QVector<double> &course, int step, bool average) {
    QVariantList points;
    for (int start = 0; start < course.size(); start += step) {
        double sum = 0;
        int count = 0;
        for (int i = start; i < qMin(start + step, course.size()); i++) {
            if (std::isnan(course.at(i)))
                continue;
            sum = average ? sum + course.at(i) : course.at(i); // there is no level between two levels
            count = average ? count + 1 : 1;
        }
        points.append(count ? sum / count : qQNaN());
    }
    return points;
}

Training Training::read(const QString &file) {
    Training training;
    FIT_SPORT sport = FIT_SPORT_INVALID;
    const QList<SessionLine> lines = open(file, &sport);
    if (lines.isEmpty())
        return training;

    const QDateTime start = lines.constFirst().time;
    const int seconds = secondsOf(lines);
    for (QVector<double> *course : {&training.power, &training.heart, &training.cadence, &training.resistance, &training.speed})
        course->fill(missing, seconds);
    // Only fields that qfit::open() fills. It leaves targets, inclination and more of SessionLine uninitialized.
    for (const SessionLine &line : qAsConst(lines)) {
        const qint64 second = start.secsTo(line.time);
        if (second < 0 || second >= seconds)
            continue;
        const int i = int(second);
        training.heart[i] = measured(line.heart, FIT_UINT8_INVALID);
        training.cadence[i] = line.cadence == FIT_UINT8_INVALID ? missing : line.cadence;
        training.resistance[i] = measured(line.resistance, FIT_UINT8_INVALID);
        // More is how FIT says that it is missing
        training.speed[i] = line.speed >= 0 && line.speed < 200 ? line.speed : missing;
        // As in the live state: nobody pedals with 0 W, then the trainer sends no power
        training.power[i] = measured(line.watt, FIT_UINT16_INVALID);
        if (line.watt == 0 && line.cadence == 0)
            training.power[i] = 0;
    }
    training.cycling = sport == FIT_SPORT_CYCLING;
    training.info.id = TrainingInfo::idOf(start);
    training.info.start = start;
    training.info.seconds = seconds;
    training.info.averagePower = average(training.power);
    training.info.averageHeart = average(training.heart);
    const double calories = lines.constLast().calories;
    const double distance = lines.constLast().distance;
    training.distance = distance > 0 && distance < 1000 ? distance : 0; // more is how FIT says that it is missing
    training.calories = calories < FIT_UINT16_INVALID ? calories : 0;
    return training;
}

QList<SessionLine> Training::lines(const QString &file) {
    FIT_SPORT sport = FIT_SPORT_INVALID;
    const QList<SessionLine> read = open(file, &sport);
    QList<SessionLine> lines;
    if (read.isEmpty())
        return lines;
    const auto known = [](double value, double invalid) { return value >= 0 && value < invalid ? value : 0; };
    const QDateTime start = read.constFirst().time;
    const int seconds = secondsOf(read);
    double distance = 0, calories = 0, height = 0;
    const auto append = [&](const SessionLine &from, int second, double stepCount) {
        const double speed = known(from.speed, 200);
        lines.append(SessionLine(speed, 0, distance, uint16_t(known(from.watt, FIT_UINT16_INVALID)),
                                 resistance_t(known(from.resistance, FIT_UINT8_INVALID)), 0,
                                 uint8_t(known(from.heart, FIT_UINT8_INVALID)), speed > 0 ? 3600 / speed : 0,
                                 uint8_t(known(from.cadence, FIT_UINT8_INVALID)), calories, height, 0, uint32_t(second),
                                 false, 0, 0, 0, 0, QGeoCoordinate(), 0, 0, 0, stepCount, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                 QList<double>(), start.addSecs(second)));
    };
    for (const SessionLine &line : read) {
        const qint64 second = start.secsTo(line.time);
        if (second < lines.size() || second >= seconds)
            continue;
        while (lines.size() < second) { // a Verbindungslücke
            append(line, lines.size(), 0);
            lines.last().setMissing();
        }
        distance = qMax(distance, known(line.distance, 1000));
        calories = qMax(calories, known(line.calories, FIT_UINT16_INVALID));
        if (line.elevationGain > 0 && line.elevationGain < 10000)
            height = line.elevationGain;
        append(line, int(second), line.stepCount);
        // In a gap the file has only the pulse, all else is what FIT says for missing
        if (line.cadence == FIT_UINT8_INVALID && line.watt == FIT_UINT16_INVALID)
            lines.last().setMissing(lines.constLast().heart);
    }
    return lines;
}
