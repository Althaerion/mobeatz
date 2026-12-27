#include "livestate.h"

#include "devices/bluetoothdevice.h"
#include "pulsesource.h"
#include "qfit.h"

#include <QQmlEngine>
#include <QtMath>
#include <algorithm>

namespace {
// The metrics with a course over time
const QStringList courses{QStringLiteral("power"), QStringLiteral("heart"), QStringLiteral("cadence"),
                          QStringLiteral("resistance")};
} // namespace

LiveState::LiveState(QObject *parent) : QObject(parent) {
    qRegisterMetaType<LiveMetric *>(); // else QML gets undefined from metric()
    QQmlEngine::setObjectOwnership(&m_plan, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_targetTime, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_template, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_earlier, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_pulseControl, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_powerControl, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_cycling, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_musicBeat, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_levelSuggestion, QQmlEngine::CppOwnership);
    const char *group = nullptr;
    for (LiveMetricDefinition definition : liveMetricDefinitions()) {
        if (!definition.group)
            definition.group = group;
        group = definition.group;
        m_metrics.append(new LiveMetric(definition, this));
    }
}

LiveMetric *LiveState::metric(const QString &id) const {
    for (QObject *object : m_metrics) {
        LiveMetric *metric = static_cast<LiveMetric *>(object);
        if (metric->id() == id)
            return metric;
    }
    return nullptr;
}

QVariantList LiveState::zoneLimits() const {
    QVariantList limits;
    for (const int limit : m_zones.limits())
        limits.append(limit);
    limits.append(m_zones.maximum());
    return limits;
}

QVariantList LiveState::series(const QString &metric, double from, double to, int maximumPoints) const {
    QVariantList points;
    for (const QPointF &point : m_history.series(metric, from, to, maximumPoints))
        points.append(point);
    return points;
}

// QZ cuts off in the file what comes before the first movement (qfit::isMoving). Nothing else may count these seconds,
// else plan, Vorlage and all noted seconds are off by them.
void LiveState::readClock(bluetoothdevice &device) {
    const int clock = QTime(0, 0).msecsTo(device.elapsedTime()) / 1000;
    const bool moving = qfit::isMoving(device.deviceType(), device.currentSpeed().value(),
                                       device.currentCadence().value(), device.wattsMetric().value());
    if (m_clock < 0 || clock < m_clock) {
        // A driver that is back after a lost connection counts from 0, its training goes on. A device that already
        // moves when it is first seen has begun as well.
        const bool goesOn = m_begin >= 0 && m_device != &device && !device.isPaused();
        m_begin = goesOn || moving ? 0 : -1;
    } else if (m_begin < 0 && moving && !device.isPaused()) {
        m_begin = clock;
    }
    m_clock = clock;
    m_device = &device;
}

bool LiveState::interrupted(double from, double to) const {
    for (const int pause : m_pauses)
        if (pause >= qFloor(from) && pause < to)
            return true;
    return m_history.interrupted(qCeil(from), qFloor(to));
}

void LiveState::update(bluetoothdevice *device, bluetoothdevice *belt) {
    const bool connected = device && device->connected();
    const bool running = connected && !device->isPaused();
    const bool simulated = device && device->property(simulatedProperty).toBool();
    const QString deviceName = device ? device->bluetoothDevice.name() : QString();
    const QString trainerName = deviceName.isEmpty() ? m_trainerName : deviceName;
    LiveMetric *heart = metric(QStringLiteral("heart"));
    heart->update(*this, device);
    const QString source = heart->available() ? ::pulseSource(device, belt, antHeartRate()) : QString();
    const bool paused = !device || device->isPaused();
    const bool statusIsNew = connected != m_connected || running != m_running || paused != m_paused || simulated != m_simulated ||
                             trainerName != m_trainerName || source != m_pulseSource;
    m_connected = connected;
    m_running = running;
    m_paused = paused;
    m_simulated = simulated;
    m_trainerName = trainerName;
    m_pulseSource = source;

    const HeartZones zones = HeartZones::current();
    if (!(zones == m_zones)) {
        m_zones = zones;
        emit zoneLimitsChanged();
    }

    // The course first and the zone next: other metrics are derived from them
    bool secondsAreNew = false;
    if (device)
        readClock(*device);
    const int seconds = device ? (begun() ? secondOf(m_clock) : 0) : m_seconds;
    if (seconds < m_seconds) { // a new training
        m_plan.trainingStarted();
        m_pulseControl.trainingStarted();
        m_powerControl.trainingStarted();
        m_earlier.trainingStarted();
        m_history.clear();
        m_pauses.clear();
        std::fill_n(m_zoneSeconds, 5, 0);
        m_resumed = false;
    }
    const int passed = seconds - m_seconds;
    if (seconds != m_seconds || (running && m_history.seconds() == 0)) {
        QHash<QString, double> values;
        for (const QString &id : courses) {
            LiveMetric *value = metric(id);
            value->update(*this, device);
            values.insert(id, value->value());
        }
        m_history.append(seconds, values);
        m_seconds = seconds;
        secondsAreNew = true;
    }
    if (device && device->isPaused() && m_seconds > 0 && (m_pauses.isEmpty() || m_pauses.last() != m_seconds))
        m_pauses.append(m_seconds);
    const int zone = m_zones.zoneOf(heart->value());
    const bool zoneIsNew = zone != m_zone;
    m_zone = zone;
    // The time of the device stands still in a pause
    if (zone > 0 && passed > 0 && passed <= LiveHistory::maximumDelay)
        m_zoneSeconds[zone - 1] += passed;

    m_plan.update(*this);
    m_targetTime.update(*this);
    m_template.update(*this);
    for (QObject *object : m_metrics)
        static_cast<LiveMetric *>(object)->update(*this, device);
    m_cycling.update(*this, device);
    if (statusIsNew)
        emit statusChanged();
    if (zoneIsNew)
        emit zoneChanged();
    if (secondsAreNew)
        emit secondsChanged();
}

void LiveState::goBackTo(int clock) {
    const int second = secondOf(clock), back = m_seconds - second;
    if (!begun() || back <= 0)
        return;
    for (const QPointF &heart : m_history.series(QStringLiteral("heart"), second + 1, m_seconds, m_seconds))
        if (const int zone = m_zones.zoneOf(heart.y()))
            m_zoneSeconds[zone - 1] = qMax(0, m_zoneSeconds[zone - 1] - 1);
    m_history.cut(second + 1);
    while (!m_pauses.isEmpty() && m_pauses.last() > second)
        m_pauses.removeLast();
    m_clock = clock;
    m_seconds = second;
    m_plan.goBack(back, second);
    m_targetTime.goBack(back);
    emit secondsChanged();
}

void LiveState::resume(const Training &training, bluetoothdevice *device) {
    clear();
    for (int i = 0; i < training.info.seconds; i++) {
        m_history.append(i, {{QStringLiteral("power"), training.power.at(i)},
                             {QStringLiteral("heart"), training.heart.at(i)},
                             {QStringLiteral("cadence"), training.cadence.at(i)},
                             {QStringLiteral("resistance"), training.resistance.at(i)}});
        if (const int zone = m_zones.zoneOf(training.heart.at(i)))
            m_zoneSeconds[zone - 1]++;
    }
    for (const TrainingInfo::Pause &pause : training.info.pauses)
        m_pauses.append(pause.second);
    m_device = device;
    m_begin = 0;
    m_seconds = m_clock = training.info.seconds - 1;
    m_pauses.append(m_seconds);
    m_earlier.trainingResumed(training.info.id);
    m_resumed = true;
    emit secondsChanged();
}

void LiveState::clear() {
    m_resumed = false;
    m_plan.trainingStarted();
    m_pulseControl.trainingStarted();
    m_powerControl.trainingStarted();
    m_earlier.trainingStarted();
    m_history.clear();
    m_pauses.clear();
    m_seconds = 0;
    m_clock = m_begin = -1;
    m_targetTime.trainingFinished();
    m_cycling.trainingFinished();
    m_trainerName.clear();
    emit statusChanged();
    std::fill_n(m_zoneSeconds, 5, 0);
    emit secondsChanged();
}
