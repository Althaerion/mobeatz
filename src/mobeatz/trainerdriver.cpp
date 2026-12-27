#include "trainerdriver.h"

#include "knowntrainers.h"

#include <QBluetoothAddress>

namespace {
const QString item = QStringLiteral("driver");
} // namespace

const QString TrainerDriver::automatic = QStringLiteral("automatik");
const QString TrainerDriver::crossTrainer = QStringLiteral("crosstrainer");

QString TrainerDriver::choice(const QBluetoothAddress &trainer) {
    return trainer.isNull() ? QString() : KnownTrainers::value(trainer.toString(), item).toString();
}

void TrainerDriver::choose(const QBluetoothAddress &trainer, const QString &driver) {
    if (!trainer.isNull())
        KnownTrainers::setValue(trainer.toString(), item, driver);
}

bool TrainerDriver::isCrossTrainer(const QBluetoothAddress &trainer) { return choice(trainer) == crossTrainer; }

// Matrix, the same name test as in bluetooth::deviceDiscovered
bool TrainerDriver::levelsInTenths(const QString &trainerName) {
    return trainerName.startsWith(QStringLiteral("CTM"), Qt::CaseInsensitive) && trainerName.length() >= 15;
}
