#include "knowntrainers.h"

#include "evaluation.h"
#include "powermodel.h"

#include <QBluetoothAddress>
#include <QSettings>

#include <algorithm>

namespace {
const QString group = QStringLiteral("mobeatz/trainers");
const QString nameItem = QStringLiteral("name"), lastUsedItem = QStringLiteral("last_used");
constexpr int serialDigits = 5; // at the end of the name. Fewer may be a model or the number on the wall

// Without an item: the folder of the trainer
QString key(const QString &address, const QString &item) {
    const QString folder = group + QLatin1Char('/') + QString(address).remove(QLatin1Char(':'));
    return item.isEmpty() ? folder : folder + QLatin1Char('/') + item;
}
} // namespace

QVector<KnownTrainer> KnownTrainers::stored() {
    QSettings settings;
    settings.beginGroup(group);
    const QStringList folders = settings.childGroups();
    settings.endGroup();

    QVector<KnownTrainer> trainers;
    for (const QString &folder : folders) {
        const QString address = QBluetoothAddress(folder.toULongLong(nullptr, 16)).toString();
        trainers.append({address, value(address, nameItem).toString(), value(address, lastUsedItem).toDateTime()});
    }
    return trainers;
}

QVector<KnownTrainer> KnownTrainers::all() {
    QVector<KnownTrainer> trainers;
    for (const KnownTrainer &trainer : stored()) {
        if (contains(trainer.address))
            trainers.append(trainer);
    }
    std::stable_sort(trainers.begin(), trainers.end(),
                     [](const KnownTrainer &a, const KnownTrainer &b) { return a.lastUsed > b.lastUsed; });
    return trainers;
}

bool KnownTrainers::namesOneDevice(const QString &name) {
    int digits = 0;
    while (digits < name.size() && name.at(name.size() - 1 - digits).isDigit())
        digits++;
    return digits >= serialDigits;
}

bool KnownTrainers::contains(const QString &address) {
    return !address.isEmpty() && QSettings().contains(key(address, lastUsedItem));
}

void KnownTrainers::remember(const QString &address, const QString &name, const QDateTime &lastUsed) {
    setValue(address, nameItem, name);
    setValue(address, lastUsedItem, lastUsed);
}

QVariant KnownTrainers::value(const QString &address, const QString &item, const QVariant &fallback) {
    return QSettings().value(key(address, item), fallback);
}

void KnownTrainers::setValue(const QString &address, const QString &item, const QVariant &value) {
    QSettings().setValue(key(address, item), value);
}

void KnownTrainers::forget(const QString &address) {
    if (address.isEmpty()) // else the whole group would go
        return;
    QStringList addresses{address};
    const QString name = value(address, nameItem).toString();
    if (namesOneDevice(name)) {
        for (const KnownTrainer &trainer : stored()) {
            if (trainer.name == name && trainer.address != address)
                addresses.append(trainer.address);
        }
    }
    QSettings settings;
    for (const QString &one : qAsConst(addresses)) {
        settings.remove(key(one, QString()));
        settings.remove(Evaluation::settingsFolder(QBluetoothAddress(one)));
        settings.remove(PowerModel::folder(name, QBluetoothAddress(one)));
    }
    // What the bikes of one model share goes with the last of them
    const QString model = PowerModel::modelFolder(name);
    for (const KnownTrainer &trainer : stored())
        if (PowerModel::modelFolder(trainer.name) == model)
            return;
    settings.remove(model);
}
