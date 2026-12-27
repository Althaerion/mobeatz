#include "trainingresume.h"

#include "mobeatzapp.h"
#include "resumestate.h"

namespace {

QVariantMap entry(const TrainingInfo &info) {
    return {{QStringLiteral("id"), info.id},
            {QStringLiteral("start"), info.start},
            {QStringLiteral("end"), info.end()},
            {QStringLiteral("seconds"), info.seconds},
            {QStringLiteral("trainer"), ResumeState::fromString(info.resume).trainer}};
}

} // namespace

void TrainingResume::update(bluetoothdevice *device) {
    const TrainingStore *store = m_app->trainings();
    if (!store)
        return;
    const LiveState &live = *m_app->live();
    const bool begun = store->tracking() && (store->resuming() || live.seconds() >= longestStart);
    QVariantMap offer;
    if (device && device->connected() && !begun) {
        const TrainingInfo info =
            store->resumable(device->deviceType(), device->property(LiveState::simulatedProperty).toBool());
        if (!info.id.isEmpty() && info.id != m_declined)
            offer = entry(info);
    }
    const bool asking = !offer.isEmpty() && !device->isPaused();
    if (offer == m_offer && asking == m_asking)
        return;
    m_offer = offer;
    m_asking = asking;
    emit changed();
}

QString TrainingResume::state(bluetoothdevice *device) const {
    LiveState &live = *m_app->live();
    ResumeState state;
    state.machine = device ? device->deviceType() : UNKNOWN;
    state.trainer = live.simulated() ? QStringLiteral("Simulierter Trainer") : live.trainerName();
    state.targetMinutes = live.targetTime()->minutes();
    state.plan = live.plan()->toJson();
    return state.toString();
}

bool TrainingResume::resume() {
    const QString id = m_offer[QStringLiteral("id")].toString();
    if (id.isEmpty() || !m_app->resumeTraining(id))
        return false;
    m_offer.clear();
    m_asking = false;
    emit changed();
    emit resumed();
    return true;
}

void TrainingResume::decline() {
    m_declined = m_offer[QStringLiteral("id")].toString();
    m_offer.clear();
    m_asking = false;
    emit changed();
}
