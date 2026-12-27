#include "trainerdriver.h"

#include "devices/deviceregistry.h"
#include "knowntrainers.h"

#include <QBluetoothAddress>
#include <QBluetoothDeviceInfo>
#include <QDateTime>

namespace {
const QString nameItem = QStringLiteral("name"); // belongs to KnownTrainers
const QString driverItem = QStringLiteral("driver"), chosenAtItem = QStringLiteral("driver_chosen_at");
const QString crossTrainerDataItem = QStringLiteral("sends_cross_trainer_data");
constexpr int modelLength = 6; // characters at the start of the name

bool sameModel(const QString &a, const QString &b) {
    return a.size() == b.size() && a.size() >= modelLength && a.left(modelLength) == b.left(modelLength);
}

qint64 chosenAt(const KnownTrainer &trainer) {
    // Choices from before this was stored: the last use says which one is newer
    const qint64 used = trainer.lastUsed.isValid() ? trainer.lastUsed.toMSecsSinceEpoch() : 0;
    return KnownTrainers::value(trainer.address, chosenAtItem, used).toLongLong();
}

/** The latest choice for a trainer with such a name, empty without one. */
template <typename Fits> QString latestChoice(Fits fits) {
    QString latest;
    qint64 latestAt = -1;
    for (const KnownTrainer &trainer : KnownTrainers::stored()) {
        const QString driver = KnownTrainers::value(trainer.address, driverItem).toString();
        if (driver.isEmpty() || !fits(trainer.name) || chosenAt(trainer) <= latestAt)
            continue;
        latest = driver;
        latestAt = chosenAt(trainer);
    }
    return latest;
}

bool sendsCrossTrainerData(const QBluetoothAddress &trainer, const QString &name) {
    if (KnownTrainers::value(trainer.toString(), crossTrainerDataItem).toBool())
        return true;
    if (!KnownTrainers::namesOneDevice(name))
        return false;
    for (const KnownTrainer &other : KnownTrainers::stored()) {
        if (other.name == name && KnownTrainers::value(other.address, crossTrainerDataItem).toBool())
            return true;
    }
    return false;
}
} // namespace

const QString TrainerDriver::automatic = QStringLiteral("automatik");
const QString TrainerDriver::crossTrainer = QStringLiteral("crosstrainer");
const QString TrainerDriver::treadmill = QStringLiteral("laufband");
const QString TrainerDriver::cycling = QStringLiteral("cycling");

TrainerDriver::Choice TrainerDriver::choice(const QBluetoothAddress &trainer, const QString &name) {
    if (trainer.isNull())
        return {automatic, NoChoice, false};
    const bool seen = sendsCrossTrainerData(trainer, name);
    if (KnownTrainers::namesOneDevice(name)) {
        const QString driver = latestChoice([&](const QString &other) { return other == name; });
        if (!driver.isEmpty())
            return {driver, ByName, seen};
    }
    const QString driver = KnownTrainers::value(trainer.toString(), driverItem).toString();
    if (!driver.isEmpty())
        return {driver, ByAddress, seen};
    const QString similar = latestChoice([&](const QString &other) { return sameModel(other, name); });
    if (!similar.isEmpty())
        return {similar, SameModel, seen};
    return {automatic, NoChoice, seen};
}

void TrainerDriver::choose(const QBluetoothAddress &trainer, const QString &name, const QString &driver) {
    if (trainer.isNull())
        return;
    const QString address = trainer.toString();
    if (!name.isEmpty())
        KnownTrainers::setValue(address, nameItem, name);
    KnownTrainers::setValue(address, driverItem, driver);
    KnownTrainers::setValue(address, chosenAtItem, QDateTime::currentMSecsSinceEpoch());
}

void TrainerDriver::crossTrainerDataSeen(const QBluetoothAddress &trainer, const QString &name) {
    if (trainer.isNull())
        return;
    if (!name.isEmpty())
        KnownTrainers::setValue(trainer.toString(), nameItem, name);
    KnownTrainers::setValue(trainer.toString(), crossTrainerDataItem, true);
}

QString TrainerDriver::forced(const QBluetoothDeviceInfo &trainer) {
    if (trainer.address().isNull())
        return QString();
    const Choice made = choice(trainer.address(), trainer.name());
    const DeviceRegistry::Entry *entry = DeviceRegistry::match(trainer);
    const BLUETOOTH_TYPE byName = entry && !entry->id.isEmpty() ? entry->type : UNKNOWN;
    if (made.driver == automatic) // where QZ has an elliptical of its own, that one knows the trainer better
        return made.sendsCrossTrainerData && byName == TREADMILL ? crossTrainer : QString();
    if ((made.driver == treadmill && byName == TREADMILL) || (made.driver == cycling && byName == BIKE))
        return QString();
    return made.driver;
}

bool TrainerDriver::bikeWithoutFtms(const QBluetoothDeviceInfo &trainer) {
    const QList<QBluetoothUuid> services = trainer.serviceUuids();
    return !services.contains(QBluetoothUuid(quint16(0x1826))) &&
           (services.contains(QBluetoothUuid(QBluetoothUuid::CyclingSpeedAndCadence)) ||
            services.contains(QBluetoothUuid(QBluetoothUuid::CyclingPower)) ||
            services.contains(QBluetoothUuid(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e")))); // ICG
}

QString TrainerDriver::description(const QBluetoothAddress &trainer, const QString &name) {
    static const char *const origins[] = {"no choice", "chosen, found by the name", "chosen, found by the address",
                                          "preselected, chosen for the same model"}; // Origin
    const Choice made = choice(trainer, name);
    return QStringLiteral("%1 (%2%3), address ends with %4")
        .arg(made.driver, QLatin1String(origins[made.origin]),
             made.driver == automatic && made.sendsCrossTrainerData ? QStringLiteral(", sends cross trainer data")
                                                                    : QString(),
             trainer.toString().right(5));
}

// Matrix, the same name test as in bluetooth::deviceDiscovered
double TrainerDriver::shownLevel(const QString &trainerName, double reported) {
    const bool tenths = trainerName.startsWith(QStringLiteral("CTM"), Qt::CaseInsensitive) && trainerName.length() >= 15;
    return tenths ? reported / 10 : reported;
}
