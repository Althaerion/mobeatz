#include "knowntrainers.h"

#include <QBluetoothAddress>
#include <QSettings>

#include <algorithm>

namespace {
const QString group = QStringLiteral("mobeatz/trainers");
const QString nameItem = QStringLiteral("name"), lastUsedItem = QStringLiteral("last_used");

QString key(const QString &address, const QString &item) {
    return group + QLatin1Char('/') + QString(address).remove(QLatin1Char(':')) + QLatin1Char('/') + item;
}
} // namespace

QVector<KnownTrainer> KnownTrainers::all() {
    QSettings settings;
    settings.beginGroup(group);
    const QStringList folders = settings.childGroups();
    settings.endGroup();

    QVector<KnownTrainer> trainers;
    for (const QString &folder : folders) {
        const QString address = QBluetoothAddress(folder.toULongLong(nullptr, 16)).toString();
        if (contains(address))
            trainers.append({address, value(address, nameItem).toString(), value(address, lastUsedItem).toDateTime()});
    }
    std::stable_sort(trainers.begin(), trainers.end(),
                     [](const KnownTrainer &a, const KnownTrainer &b) { return a.lastUsed > b.lastUsed; });
    return trainers;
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
