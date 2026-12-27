#include "powermodel.h"

#include "devices/bluetoothdevice.h"
#include "knowntrainers.h"

#include <QSettings>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
constexpr double cadenceStep = 5; // rpm, of the means
constexpr int oldest = 30;        // seconds in a mean: the newest one counts at least 1/30
constexpr int storedCount = 10;   // and at least 1/11 after it was loaded

// Calm: this many seconds on one level with nearly the same cadence
constexpr int calmSeconds = 5;
constexpr qint64 calmTime = 7000;                     // ms, they come within
constexpr double calmRange = 4, lowestCadence = 20; // rpm

// The fit: what is this far away counts 0.6, twice as far 0.14. Tried on recordings of an elliptical with 25 levels
// (levels are wider for bikes, see bikeReach)
constexpr double smallestLevelWidth = 3, cadenceWidth = 12;
constexpr double noise = 0.04; // of a mean: what the formula and the trainer are off
constexpr int enough = 10;     // seconds, more make a mean no better

using Terms = std::array<double, 3>;
// All near 1, for the numbers in the matrix
Terms termsOf(double level, double cadence) {
    const double c = cadence / 60, l = level / 10;
    return {c, c * l, c * c * l};
}

QString keyIn(const QString &folder, bluetoothdevice &device) {
    const Evaluation &evaluation = device.evaluation;
    QString key = folder + QLatin1Char('/') + QString::fromLatin1(device.metaObject()->className()) + QLatin1Char('-') +
                  Evaluation::id(evaluation.mode());
    if (evaluation.power().source == Evaluation::Sensor || evaluation.cadence().source == Evaluation::Sensor)
        key += QStringLiteral("-sensor");
    return key;
}
} // namespace

void PowerModel::load(const QString &key) {
    if (key == m_key)
        return;
    store();
    m_key = key;
    m_new = false;
    m_means.clear();
    m_samples.clear();
    // "8 12 60.5 120.3 10" for each mean: level, step, cadence, power, seconds
    const QStringList means = QSettings().value(key).toString().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &mean : means) {
        const QStringList parts = mean.split(QLatin1Char(' '));
        const Mean one{parts.value(2).toDouble(), parts.value(3).toDouble(), qMin(storedCount, parts.value(4).toInt()), true};
        if (one.cadence >= lowestCadence && one.power > 0 && one.count > 0)
            m_means.insert({parts.at(0).toInt(), parts.at(1).toInt()}, one);
    }
}

void PowerModel::store() {
    if (!m_new || m_key.isEmpty())
        return;
    m_new = false;
    QStringList means;
    for (auto mean = m_means.constBegin(); mean != m_means.constEnd(); ++mean) {
        means << QStringLiteral("%1 %2 %3 %4 %5")
                     .arg(mean.key().first)
                     .arg(mean.key().second)
                     .arg(mean->cadence, 0, 'f', 1)
                     .arg(mean->power, 0, 'f', 1)
                     .arg(mean->count);
    }
    QSettings().setValue(m_key, means.join(QLatin1Char(';')));
}

QString PowerModel::folder(const QString &name, const QBluetoothAddress &address) {
    QString device = KnownTrainers::namesOneDevice(name) ? name : address.toString();
    return QStringLiteral("mobeatz/power_model/") + device.remove(QLatin1Char(':')).replace(QLatin1Char('/'), QLatin1Char('_'));
}

QString PowerModel::keyFor(bluetoothdevice &device) {
    const QBluetoothDeviceInfo &info = device.bluetoothDevice;
    return keyIn(folder(info.name(), info.address()), device);
}

QString PowerModel::modelFolder(const QString &name) {
    int end = name.size();
    while (end > 0 && name.at(end - 1).isDigit())
        end--;
    // "BIKE 7" is a BIKE, but "IC8" is the model
    const bool numbered = KnownTrainers::namesOneDevice(name) || (end > 0 && !name.at(end - 1).isLetterOrNumber());
    QString model = numbered ? name.left(end) : name;
    while (!model.isEmpty() && !model.at(model.size() - 1).isLetterOrNumber())
        model.chop(1);
    return QStringLiteral("mobeatz/bike_model/") + (model.isEmpty() ? QStringLiteral("-") : model.replace(QLatin1Char('/'), QLatin1Char('_')));
}

QString PowerModel::keyForModel(bluetoothdevice &device) { return keyIn(modelFolder(device.bluetoothDevice.name()), device); }

void PowerModel::forget() {
    m_means.clear();
    m_samples.clear();
}

bool PowerModel::remembers() const {
    return std::any_of(m_means.constBegin(), m_means.constEnd(), [](const Mean &mean) { return mean.loaded; });
}

void PowerModel::scaleRemembered(double share) {
    for (Mean &mean : m_means)
        if (mean.loaded)
            mean.power *= share;
}

bool PowerModel::measured(qint64 now, int level, double cadence, double power, bool learns) {
    const bool usable = level > 0 && cadence >= lowestCadence && power > 0 && qIsFinite(cadence) && qIsFinite(power);
    if (!usable || (!m_samples.isEmpty() && m_samples.constLast().level != level))
        m_samples.clear();
    if (!usable)
        return false;
    m_samples.append({now, level, cadence, power});
    if (m_samples.size() > calmSeconds)
        m_samples.removeFirst();
    if (m_samples.size() < calmSeconds || now - m_samples.constFirst().time > calmTime)
        return false;
    double lowest = cadence, highest = cadence, cadences = 0, powers = 0;
    for (const Sample &sample : qAsConst(m_samples)) {
        lowest = qMin(lowest, sample.cadence);
        highest = qMax(highest, sample.cadence);
        cadences += sample.cadence / calmSeconds;
        powers += sample.power / calmSeconds;
    }
    if (highest - lowest > calmRange)
        return false;
    if (!learns)
        return true;
    Mean &mean = m_means[{level, qRound(cadences / cadenceStep)}];
    mean.count = qMin(oldest, mean.count + 1);
    mean.cadence += (cadences - mean.cadence) / mean.count;
    mean.power += (powers - mean.power) / mean.count;
    mean.loaded = false;
    m_new = true;
    return true;
}

PowerModel::Prediction PowerModel::at(int level, double cadence) const {
    if (level < 1 || !(cadence >= lowestCadence))
        return {};
    // Least squares, weighted: a[] w = b, in shares of the power of each mean. w are a, b and d of the formula
    double a[3][3] = {}, b[3] = {}, near = 0, nearPower = 0;
    for (auto mean = m_means.constBegin(); mean != m_means.constEnd(); ++mean) {
        const double levelWidth = qMax(smallestLevelWidth, m_reach * qMin(level, mean.key().first));
        const double levels = (mean.key().first - level) / levelWidth, cadences = (mean->cadence - cadence) / cadenceWidth;
        const double share = std::exp(-(levels * levels + cadences * cadences) / 2) * qMin(1.0, double(mean->count) / enough);
        const double weight = share / (noise * noise);
        near += share;
        nearPower += share * mean->power;
        const Terms terms = termsOf(mean.key().first, mean->cadence);
        for (int i = 0; i < 3; i++) {
            b[i] += weight * terms[i] / mean->power;
            for (int k = 0; k < 3; k++)
                a[i][k] += weight * terms[i] * terms[k] / (mean->power * mean->power);
        }
    }
    if (near < 1e-6)
        return {};
    // Before any value a, b and d are 0, give or take the power nearby. What the values say nothing about stays there and
    // makes the error large
    for (int i = 0; i < 3; i++)
        a[i][i] += (near / nearPower) * (near / nearPower);
    // The inverse of a symmetric matrix
    double inverse[3][3];
    const auto minor = [&a](int i, int k) {
        const int i1 = (i + 1) % 3, i2 = (i + 2) % 3, k1 = (k + 1) % 3, k2 = (k + 2) % 3;
        return a[i1][k1] * a[i2][k2] - a[i1][k2] * a[i2][k1];
    };
    const double determinant = a[0][0] * minor(0, 0) + a[0][1] * minor(0, 1) + a[0][2] * minor(0, 2);
    if (!(determinant > 0))
        return {};
    const Terms terms = termsOf(level, cadence);
    double power = 0, variance = 0;
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) {
            inverse[i][k] = minor(i, k) / determinant;
            power += terms[i] * inverse[i][k] * b[k];
            variance += terms[i] * inverse[i][k] * terms[k];
        }
    }
    if (!(power > 0) || !(variance >= 0))
        return {};
    return {power, std::sqrt(variance) / power};
}
