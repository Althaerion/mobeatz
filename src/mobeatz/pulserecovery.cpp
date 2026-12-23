#include "pulserecovery.h"

#include "appfunctions.h"
#include "devices/bluetoothdevice.h"
#include "heartzones.h"
#include "progress.h"
#include "pulsecontrol.h"
#include "trainingstore.h"

#include <QDateTime>
#include <cmath>
#ifdef Q_OS_LINUX
#include <time.h>
#endif

namespace {
// The mean of five seconds. A belt sends once a second: one wrong value counts a fifth. The pulse falls by about half a
// beat a second, so a longer mean would be more of another time than of this one
constexpr qint64 meanTime = 5000; // ms
constexpr int neededValues = 3;   // in that time, a source that falls silent has fewer

// Pedaling on. The last strides and the flywheel take some seconds, a single wrong value is none
constexpr qint64 runningOut = 10000; // ms
constexpr int neededSeconds = 5;
constexpr double lowestCadence = 20; // rpm, as in PulseControl: below nobody trains
constexpr double lowestPower = 20;   // W

// The first change of a pulse that stood still before the end. That may be a steady one, which then begins to fall by
// single beats. A stuck one jumps to where the pulse really is
constexpr int largestStep = 5;

const QString measuring = QStringLiteral("measuring");
} // namespace

qint64 PulseRecovery::clock() {
#ifdef Q_OS_LINUX // and Android
    timespec time;
    if (clock_gettime(CLOCK_BOOTTIME, &time) == 0)
        return qint64(time.tv_sec) * 1000 + time.tv_nsec / 1000000;
#endif
    return QDateTime::currentMSecsSinceEpoch();
}

void PulseRecovery::setStore(TrainingStore *store) {
    m_store = store;
    connect(store, &TrainingStore::finished, this, &PulseRecovery::begin);
}

int PulseRecovery::secondsLeft() const {
    return m_state == measuring ? int((m_stopped + duration - m_now + 999) / 1000) : 0;
}

int PulseRecovery::pulse() const {
    return !m_samples.isEmpty() && m_now - m_samples.constLast().time < PulseControl::silentTime
               ? m_samples.constLast().value : 0;
}

void PulseRecovery::stop() {
    m_stopped = m_now;
    m_movedSeconds = 0;
    m_before = mean(m_now);
    m_stoodStill = m_now - m_sameSince >= PulseControl::frozenTime;
    m_after = 0;
    m_state = HeartZones::current().zoneOf(m_before) >= 2 ? measuring : QString();
}

void PulseRecovery::begin(const QString &id) {
    if (m_stopped == 0) // ended without a pause
        stop();
    else if (!m_id.isEmpty()) // of another training already, nobody has trained since
        m_state.clear();
    m_earlier.clear();
    m_id = AppFunctions::isOn(QStringLiteral("history")) ? id : QString();
    if (state() == QStringLiteral("measured"))
        store();
    emitChanges();
}

void PulseRecovery::update(bluetoothdevice *device, int antHeartRate, bool paused, qint64 now) {
    const bool clockWasSet = now < m_now;
    m_now = now;
    if (clockWasSet) { // nobody knows how long it was
        m_samples.clear();
        if (m_state == measuring)
            m_state = QStringLiteral("failed");
    }
    if (device != m_device) {
        m_device = device;
        m_sequence = m_cadenceSequence = m_powerSequence = 0;
    }
    metric heart = device ? device->currentHeart() : metric();
    if (heart.updateSequence() != m_sequence) {
        m_sequence = heart.updateSequence();
        add(qRound(heart.value()));
    } else if (antHeartRate > 0 && (m_samples.isEmpty() || now - m_samples.constLast().time >= 1000)) {
        add(antHeartRate);
    }

    const bool pedaling = pedals(device);
    if (!paused) { // it goes on, or the next training
        m_stopped = 0;
        cancel();
        return;
    }
    if (m_stopped == 0)
        stop();
    if (m_state == measuring && now >= m_stopped + duration) {
        evaluate();
        if (state() == QStringLiteral("measured"))
            store();
    } else if (m_state == measuring && pedaling && now >= m_stopped + runningOut && now / 1000 != m_movedAt) {
        m_movedAt = now / 1000;
        if (++m_movedSeconds >= neededSeconds)
            m_state = QStringLiteral("moved");
    }
    emitChanges();
}

// Only what the trainer has just sent: a silent one leaves its last values
bool PulseRecovery::pedals(bluetoothdevice *device) {
    if (!device)
        return false;
    metric cadence = device->currentCadence(), power = device->wattsMetric();
    const bool strides = cadence.updateSequence() != m_cadenceSequence && cadence.value() >= lowestCadence;
    const bool watts = power.updateSequence() != m_powerSequence && power.value() >= lowestPower;
    m_cadenceSequence = cadence.updateSequence();
    m_powerSequence = power.updateSequence();
    return strides || watts;
}

void PulseRecovery::add(int value) {
    if (value <= 0) // the driver has none
        return;
    if (m_samples.isEmpty() || value != m_samples.constLast().value)
        m_sameSince = m_now;
    if (m_state == measuring && m_stoodStill && value != m_before) {
        m_stoodStill = false;
        if (qAbs(value - m_before) > largestStep)
            m_state = QStringLiteral("failed");
    }
    if (!m_samples.isEmpty() && m_now / 1000 == m_samples.constLast().time / 1000)
        m_samples.last() = {m_now, value};
    else
        m_samples.append({m_now, value});
    while (m_now - m_samples.constFirst().time > PulseControl::silentTime)
        m_samples.removeFirst();
}

int PulseRecovery::mean(qint64 end) const {
    double sum = 0;
    int count = 0;
    for (const Sample &sample : m_samples) {
        if (sample.time > end || sample.time <= end - meanTime)
            continue;
        sum += sample.value;
        count++;
    }
    return count >= neededValues ? qRound(sum / count) : 0;
}

void PulseRecovery::evaluate() {
    m_after = mean(m_stopped + duration);
    // A value a second: the first one of those thirty seconds is up to a second younger
    const bool frozen = m_stopped + duration - m_sameSince >= PulseControl::frozenTime - 1000;
    m_state = m_after == 0 || frozen ? QStringLiteral("failed") : QStringLiteral("measured");
}

void PulseRecovery::store() {
    const TrainingInfo info = m_store->info(m_id);
    if (!info.simulated) {
        for (const TrainingInfo &other : m_store->all()) { // newest first
            if (other.start < info.start && other.device == info.device && Progress::counts(other) &&
                !std::isnan(other.heartRecovery)) {
                m_earlier = {{QStringLiteral("value"), int(other.heartRecovery)}, {QStringLiteral("date"), other.start}};
                break;
            }
        }
    }
    m_store->set(m_id, {{QStringLiteral("heart_recovery"), drop()}});
}

void PulseRecovery::cancel() {
    m_state.clear();
    m_id.clear();
    emitChanges();
}

void PulseRecovery::emitChanges() {
    const QVariantList shown = state().isEmpty() ? QVariantList()
                                                 : QVariantList{m_state, m_id, secondsLeft(), pulse(), m_before, m_after};
    if (shown == m_shown)
        return;
    m_shown = shown;
    emit changed();
}
