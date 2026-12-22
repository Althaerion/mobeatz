#include "deviceselection.h"

#include "devices/bluetooth.h"
#include "devices/deviceregistry.h"
#include "knowntrainers.h"
#include "livestate.h"
#include "qzsettings.h"
#include "trainerdriver.h"

#include <QQmlEngine>
#include <QSettings>

namespace {
const QString automaticKey = QStringLiteral("mobeatz/auto_connect");
// The belt behind heart_rate_belt_name, which has no address. With another name there it is out of date
const QString beltNameKey = QStringLiteral("mobeatz/belt_name"), beltAddressKey = QStringLiteral("mobeatz/belt_address");

constexpr qint64 silentMs = 20000;       // a connection takes some seconds
constexpr qint64 searchedLongMs = 15000; // one search takes 10 s
constexpr qint64 searchAgainMs = 15000;  // Android allows 5 starts in 30 s
constexpr qint64 beltDelayMs = 5000;     // bluetooth connects a belt it has seen by itself
constexpr qint64 beltAgainMs = 60000;
constexpr int beltSearchLimit = 5;

bool isTrainer(const QBluetoothDeviceInfo &device) {
    const DeviceRegistry::Entry *entry = DeviceRegistry::match(device);
    return entry && !entry->id.isEmpty();
}

bool isBelt(const QBluetoothDeviceInfo &device) {
    const QList<QBluetoothUuid> services = device.serviceUuids();
    return services.contains(QBluetoothUuid(QBluetoothUuid::HeartRate)) &&
           !bluetooth::advertisesFitnessMachine(services) && !isTrainer(device);
}
} // namespace

DeviceSelection::DeviceSelection(bluetooth *manager, QObject *parent)
    : QObject(parent), m_manager(manager), m_trainers(isTrainer), m_belts(isBelt),
      m_now(QDateTime::currentMSecsSinceEpoch()) {
    QQmlEngine::setObjectOwnership(&m_trainers, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(&m_belts, QQmlEngine::CppOwnership);
    manager->mobeatzGate.closed = true;
    manager->mobeatzGate.belt = QBluetoothAddress(beltAddress());
    connect(manager, &bluetooth::deviceSeen, this, [this](const QBluetoothDeviceInfo &device) {
        m_trainers.seen(device, m_now);
        m_belts.seen(device, m_now);
    });
}

bool DeviceSelection::searching() const { return m_manager->isSearching(); }

void DeviceSelection::setOpen(bool open) {
    if (m_open == open)
        return;
    m_open = open;
    m_openSince = m_now;
    m_searchedLong = false;
    m_manager->setGymModeWindowOpen(open);
    if (open) {
        m_lastSearch = m_now;
        m_manager->searchForDeviceList();
    }
    emit changed();
}

QString DeviceSelection::trainerAddress() const {
    const QBluetoothAddress &address = m_manager->mobeatzGate.trainer;
    return address.isNull() ? QString() : address.toString();
}

QString DeviceSelection::trainerDriver() const {
    return TrainerDriver::isCrossTrainer(m_manager->mobeatzGate.trainer) ? TrainerDriver::crossTrainer
                                                                         : TrainerDriver::automatic;
}

void DeviceSelection::setTraining(bool training) {
    if (m_training == training)
        return;
    m_training = training;
    emit changed();
}

QVariantMap DeviceSelection::knownTrainers() const {
    QVariantMap days;
    for (const KnownTrainer &trainer : KnownTrainers::all())
        days.insert(trainer.address, trainer.lastUsed.toString(QStringLiteral("dd.MM.yyyy")));
    return days;
}

bool DeviceSelection::automatic() const { return QSettings().value(automaticKey, false).toBool(); }

void DeviceSelection::setAutomatic(bool automatic) {
    QSettings().setValue(automaticKey, automatic);
    if (automatic)
        m_waitForChoice = false;
    emit changed();
}

void DeviceSelection::chooseTrainer(const QString &address) {
    const QBluetoothDeviceInfo device = m_trainers.device(address);
    if (!device.isValid() || address == trainerAddress())
        return;
    emit trainerWanted();
    m_manager->onlyDiscover = false; // left by the device list of QZ, restart() would do nothing
    if (m_manager->device())
        m_manager->restart();
    m_manager->mobeatzGate.trainer = device.address();
    m_trainerName = device.name();
    m_wasConnected = false;
    m_trainerSilent = false;
    m_silentSince = m_lastTry = m_now;
    m_beltSearches = 0;
    // Was seen a moment ago: no new search is needed
    m_manager->deviceDiscovered(device);
    emit changed();
}

void DeviceSelection::releaseTrainer() {
    m_waitForChoice = true;
    m_manager->mobeatzGate.trainer.clear();
    m_trainerName.clear();
    m_trainerSilent = false;
    m_manager->onlyDiscover = false;
    if (m_manager->device())
        m_manager->restart();
    emit changed();
}

void DeviceSelection::chooseDriver(const QString &driver) {
    const QBluetoothAddress trainer = m_manager->mobeatzGate.trainer;
    if (trainer.isNull() || m_training)
        return;
    const QString before = trainerDriver();
    TrainerDriver::choose(trainer, driver);
    m_crossTrainerProposed = false;
    if (trainerDriver() != before && m_manager->device()) {
        // The search finds the trainer again as soon as it is let go
        m_wasConnected = false;
        m_silentSince = m_lastTry = m_now;
        m_manager->onlyDiscover = false;
        m_manager->restart();
    }
    emit changed();
}

void DeviceSelection::forgetTrainer(const QString &address) {
    if (address == trainerAddress())
        return;
    KnownTrainers::forget(address);
    emit changed();
}

QString DeviceSelection::beltName() const {
    const QString name =
        QSettings().value(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name).toString();
    return name.startsWith(QStringLiteral("Disabled")) ? QString() : name;
}

QString DeviceSelection::beltAddress() const {
    const QString name = beltName();
    QSettings settings;
    return !name.isEmpty() && settings.value(beltNameKey).toString() == name ? settings.value(beltAddressKey).toString()
                                                                             : QString();
}

bool DeviceSelection::beltConnected() const {
    bluetoothdevice *belt = m_manager->heartRateDevice();
    return belt && belt->connected();
}

void DeviceSelection::chooseBelt(const QString &address) {
    const QBluetoothDeviceInfo device = m_belts.device(address);
    if (!device.isValid())
        return;
    {
        QSettings settings;
        settings.setValue(QZSettings::heart_rate_belt_name, device.name());
        settings.setValue(beltNameKey, device.name());
        settings.setValue(beltAddressKey, address);
    }
    m_manager->mobeatzGate.belt = device.address();
    m_beltSearches = 0;
    m_lastBeltSearch = m_now;
    m_manager->reconnectHeartRateBelt(device.name(), address);
    emit changed();
}

void DeviceSelection::chooseNoBelt() {
    QSettings().setValue(QZSettings::heart_rate_belt_name, QZSettings::default_heart_rate_belt_name);
    m_manager->mobeatzGate.belt.clear();
    m_manager->reconnectHeartRateBelt(QZSettings::default_heart_rate_belt_name);
    emit changed();
}

void DeviceSelection::update(bluetoothdevice *device, qint64 now) {
    m_now = now;
    m_trainers.tidy(now);
    m_belts.tidy(now);
    m_manager->mobeatzGate.belt = QBluetoothAddress(beltAddress());

    const bool connected = device && device->connected();
    if (connected) {
        const QBluetoothDeviceInfo &info = device->bluetoothDevice;
        if (!m_wasConnected && !trainerAddress().isEmpty() && info.address() == m_manager->mobeatzGate.trainer) {
            m_wasConnected = true;
            KnownTrainers::remember(trainerAddress(), m_trainerName, QDateTime::currentDateTime());
        }
        if (!m_connectedSince)
            m_connectedSince = now;
        m_silentSince = now;
        connectBelt(device);
    } else {
        m_connectedSince = 0;
        // Most drivers do not try again when the first connection fails. Later they do, or they ask for a restart
        if (device && !trainerAddress().isEmpty() && !m_wasConnected && now - m_lastTry > silentMs) {
            m_lastTry = now;
            m_manager->restart();
            device = nullptr;
        }
        if (!device)
            connectKnownTrainer();
    }
    m_crossTrainerProposed = connected && device->deviceType() == TREADMILL &&
                             device->evaluation.hasCrossTrainerData() &&
                             TrainerDriver::choice(m_manager->mobeatzGate.trainer).isEmpty();
    m_trainerSilent = !connected && !trainerAddress().isEmpty() && now - m_silentSince > silentMs;
    m_searchedLong = m_open && now - m_openSince > searchedLongMs;
    search(connected);
    emitChanges();
}

void DeviceSelection::connectKnownTrainer() {
    if (m_waitForChoice || !trainerAddress().isEmpty() || !automatic() ||
        QSettings().value(QZSettings::fakedevice_elliptical, QZSettings::default_fakedevice_elliptical).toBool())
        return;
    const QStringList found = m_trainers.addresses(); // the strongest first
    const QVector<KnownTrainer> known = KnownTrainers::all();
    if (!known.isEmpty() && found.contains(known.constFirst().address)) {
        chooseTrainer(known.constFirst().address);
        return;
    }
    // The last used one may still be found
    if (searching())
        return;
    for (const QString &address : found) {
        if (KnownTrainers::contains(address)) {
            chooseTrainer(address);
            return;
        }
    }
}

// The belt was not seen before the trainer was connected, for example because it was put on later
void DeviceSelection::connectBelt(bluetoothdevice *device) {
    if (m_manager->heartRateDevice() || beltName().isEmpty() || m_beltSearches >= beltSearchLimit ||
        m_now - m_connectedSince < beltDelayMs || (m_beltSearches > 0 && m_now - m_lastBeltSearch < beltAgainMs) ||
        device->property(LiveState::simulatedProperty).toBool())
        return;
    m_beltSearches++;
    m_lastBeltSearch = m_now;
    m_manager->reconnectHeartRateBelt(beltName(), beltAddress());
}

void DeviceSelection::search(bool connected) {
    const QString problem = connected && !m_open ? QString() : problemOfPhone();
    const bool solved = problem.isEmpty() && !m_problem.isEmpty();
    m_problem = problem;
    if (solved)
        m_openSince = m_now;
    // Without a trainer bluetooth goes on by itself, unless the phone refused the search
    if (!problem.isEmpty() || searching() || (!solved && (!m_open || m_now - m_lastSearch < searchAgainMs)))
        return;
    m_lastSearch = m_now;
    if (connected || !m_manager->device()) // not while a connection is being made
        m_manager->searchForDeviceList();
}

void DeviceSelection::emitChanges() {
    const QVariantList shown{searching(),     m_searchedLong, m_problem,  trainerAddress(), m_trainerName, m_trainerSilent,
                             knownTrainers(), automatic(),    beltName(), beltAddress(),    beltConnected(), m_crossTrainerProposed};
    if (shown == m_shown)
        return;
    m_shown = shown;
    emit changed();
}
