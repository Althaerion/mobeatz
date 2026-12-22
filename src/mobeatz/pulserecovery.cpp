#include "pulserecovery.h"

#include "appfunctions.h"
#include "devices/bluetoothdevice.h"
#include "heartzones.h"
#include "progress.h"
#include "pulsecontrol.h"
#include "trainingstore.h"

#include <cmath>

namespace {
// The mean of five seconds. A belt sends once a second: one wrong value counts a fifth. The pulse falls by about half a
// beat a second, so a longer mean would be more of another time than of this one
constexpr qint64 meanTime = 5000; // ms
constexpr int neededValues = 3;   // in that time, a source that falls silent has fewer
} // namespace

void PulseRecovery::setStore(TrainingStore *store) {
    m_store = store;
    connect(store, &TrainingStore::finished, this, &PulseRecovery::begin);
}

int PulseRecovery::secondsLeft() const {
    return m_state == QStringLiteral("measuring") ? int((m_begin + duration - m_now + 999) / 1000) : 0;
}

int PulseRecovery::pulse() const {
    return !m_samples.isEmpty() && m_now - m_samples.constLast().time < PulseControl::silentTime
               ? m_samples.constLast().value : 0;
}

void PulseRecovery::begin(const QString &id) {
    m_id = id;
    m_begin = m_now;
    m_before = mean(m_now);
    m_after = 0;
    m_earlier.clear();
    m_state.clear();
    if (AppFunctions::isOn(QStringLiteral("history")) && HeartZones::current().zoneOf(m_before) >= 2)
        m_state = QStringLiteral("measuring");
    emitChanges();
}

void PulseRecovery::update(bluetoothdevice *device, int antHeartRate, qint64 now) {
    const bool clockWasSet = now < m_now;
    m_now = now;
    if (clockWasSet) { // nobody knows how long it was
        m_samples.clear();
        if (m_state == QStringLiteral("measuring"))
            m_state = QStringLiteral("failed");
    }
    if (device != m_device) {
        m_device = device;
        m_sequence = 0;
    }
    metric heart = device ? device->currentHeart() : metric();
    if (heart.updateSequence() != m_sequence) {
        m_sequence = heart.updateSequence();
        add(qRound(heart.value()));
    } else if (antHeartRate > 0 && (m_samples.isEmpty() || now - m_samples.constLast().time >= 1000)) {
        add(antHeartRate);
    }

    if (m_state == QStringLiteral("measuring") && now >= m_begin + duration)
        finish();
    emitChanges();
}

void PulseRecovery::add(int value) {
    if (value <= 0) // the driver has none
        return;
    if (m_samples.isEmpty() || value != m_samples.constLast().value)
        m_sameSince = m_now;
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

void PulseRecovery::finish() {
    m_after = mean(m_begin + duration);
    // A value a second: the first one of those thirty seconds is up to a second younger
    const bool frozen = m_begin + duration - m_sameSince >= PulseControl::frozenTime - 1000;
    if (m_after == 0 || frozen) {
        m_state = QStringLiteral("failed");
        return;
    }
    m_state = QStringLiteral("measured");
    if (!m_store)
        return;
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
    emitChanges();
}

void PulseRecovery::emitChanges() {
    const QVariantList shown = m_state.isEmpty() ? QVariantList()
                                                 : QVariantList{m_state, m_id, secondsLeft(), pulse(), m_before, m_after};
    if (shown == m_shown)
        return;
    m_shown = shown;
    emit changed();
}
