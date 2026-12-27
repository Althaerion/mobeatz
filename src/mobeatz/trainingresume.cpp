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

// A simulated one is asked for as before: nobody starts the app to go on with it
void TrainingResume::secureInterrupted() {
    TrainingStore *store = m_app->trainings();
    const TrainingInfo interrupted = store->interrupted();
    if (!interrupted.simulated && TrainingStore::canGoOn(interrupted))
        m_interrupted = store->info(store->recover());
    m_ready = true;
    emit changed();
}

void TrainingResume::update(bluetoothdevice *device) {
    const TrainingStore *store = m_app->trainings();
    if (!store)
        return;
    if (!m_ready)
        secureInterrupted();
    const LiveState &live = *m_app->live();
    const bool begun = store->tracking() && (store->resuming() || live.seconds() >= longestStart);
    m_connected = device && device->connected();
    if (begun)
        m_waiting.clear();
    if (begun || !TrainingStore::canGoOn(m_interrupted))
        m_interrupted = TrainingInfo();
    TrainingInfo info = m_interrupted;
    if (m_connected)
        info = begun ? TrainingInfo()
                     : store->resumable(device->deviceType(), device->property(LiveState::simulatedProperty).toBool());
    if (m_connected && waiting() && info.id == m_waiting) {
        m_waiting.clear();
        m_offer = entry(info);
        if (resume())
            return; // else the question comes again and tells it
    }
    const QVariantMap offer = info.id.isEmpty() || info.id == m_declined || info.id == m_waiting ? QVariantMap() : entry(info);
    const bool asking = !offer.isEmpty() && !(m_connected && device->isPaused());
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
    if (id.isEmpty() || (m_connected && !m_app->resumeTraining(id)))
        return false;
    if (!m_connected)
        m_waiting = id;
    m_offer.clear();
    m_asking = false;
    emit changed();
    if (m_connected)
        emit resumed();
    return true;
}

void TrainingResume::decline() {
    m_declined = m_offer[QStringLiteral("id")].toString();
    m_offer.clear();
    m_asking = false;
    emit changed();
}
