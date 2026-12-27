#ifndef MOBEATZ_KNOWNTRAINERS_H
#define MOBEATZ_KNOWNTRAINERS_H

#include <QDateTime>
#include <QString>
#include <QVariant>
#include <QVector>

struct KnownTrainer {
    QString address;
    QString name;
    QDateTime lastUsed;
};

/**
 * The trainers that were connected before, told apart by their Bluetooth address, and what is stored for each:
 * settings "mobeatz/trainers/<address without colons>/<item>". The items "name" and "last_used" belong to this class,
 * others may be added with setValue().
 */
namespace KnownTrainers {
/** The last used one first. */
QVector<KnownTrainer> all();
/** Every address with something stored, also those that were never connected. */
QVector<KnownTrainer> stored();
/** The name ends with a serial number: it stands for one device, also with another address. Others are given to many
    ("BIKE 1"). */
bool namesOneDevice(const QString &name);
bool contains(const QString &address);
void remember(const QString &address, const QString &name, const QDateTime &lastUsed);
QVariant value(const QString &address, const QString &item, const QVariant &fallback = QVariant());
void setValue(const QString &address, const QString &item, const QVariant &value);
/** Deletes everything stored for this trainer, also its evaluation modes (Evaluation::settingsFolder()), PowerModel and what is
    stored for its other addresses, see namesOneDevice(). */
void forget(const QString &address);
} // namespace KnownTrainers

#endif // MOBEATZ_KNOWNTRAINERS_H
