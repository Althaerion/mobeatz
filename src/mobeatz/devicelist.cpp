#include "devicelist.h"

#include <QBluetoothAddress>
#include <QtMath>

#include <algorithm>

namespace {
constexpr double smoothingMs = 4000;  // after this time a new signal counts for about two thirds
constexpr double clearlyStronger = 5; // dB
constexpr qint64 goneMs = 30000;      // longer than the pause between two searches
constexpr double unknownSignal = -100;

bool measured(qint16 rssi) { return rssi < 0 && rssi > -127; } // Qt has 0 for unknown, Android 127
} // namespace

DeviceList::DeviceList(std::function<bool(const QBluetoothDeviceInfo &)> belongs, QObject *parent)
    : QAbstractListModel(parent), m_belongs(std::move(belongs)) {}

int DeviceList::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : m_entries.size(); }

QVariant DeviceList::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_entries.size())
        return QVariant();
    const Entry &entry = m_entries.at(index.row());
    switch (role) {
    case AddressRole:
        return entry.device.address().toString();
    case NameRole:
        return entry.device.name();
    case SignalRole:
        return entry.signal;
    case BarsRole:
        return entry.signal > -60 ? 4 : entry.signal > -72 ? 3 : entry.signal > -85 ? 2 : 1;
    case SameNameRole:
        return std::count_if(m_entries.begin(), m_entries.end(), [&entry](const Entry &other) {
                   return other.device.name() == entry.device.name();
               }) > 1;
    }
    return QVariant();
}

QHash<int, QByteArray> DeviceList::roleNames() const {
    return {{AddressRole, "address"}, {NameRole, "name"}, {SignalRole, "signalStrength"}, {BarsRole, "bars"},
            {SameNameRole, "sameName"}};
}

QStringList DeviceList::addresses() const {
    QStringList all;
    for (const Entry &entry : m_entries)
        all.append(entry.device.address().toString());
    return all;
}

QBluetoothDeviceInfo DeviceList::device(const QString &address) const {
    const int row = indexOf(address);
    return row < 0 ? QBluetoothDeviceInfo() : m_entries.at(row).device;
}

void DeviceList::seen(const QBluetoothDeviceInfo &device, qint64 now) {
    const int row = indexOf(device.address().toString());
    const bool belongs = !device.name().isEmpty() && m_belongs(device);
    if (row < 0) {
        if (!belongs)
            return;
        beginInsertRows(QModelIndex(), m_entries.size(), m_entries.size());
        m_entries.append({device, measured(device.rssi()) ? device.rssi() : unknownSignal, now});
        endInsertRows();
        emit countChanged();
    } else {
        Entry &entry = m_entries[row];
        if (measured(device.rssi())) {
            // The longer the last one is ago, the less it counts
            const double weight = 1 - qExp(-qMax<qint64>(now - entry.lastSeen, 100) / smoothingMs);
            entry.signal = entry.signal == unknownSignal ? device.rssi()
                                                         : entry.signal + weight * (device.rssi() - entry.signal);
        }
        if (belongs)
            entry.device = device; // else a part of the advertisement is missing
        entry.lastSeen = now;
    }
    // All rows: a second device of this name changes the first one too
    emit dataChanged(index(0), index(m_entries.size() - 1));
}

void DeviceList::tidy(qint64 now) {
    if (m_frozen)
        return;
    bool changed = false;
    for (int row = m_entries.size() - 1; row >= 0; row--) {
        if (now - m_entries.at(row).lastSeen <= goneMs)
            continue;
        beginRemoveRows(QModelIndex(), row, row);
        m_entries.removeAt(row);
        endRemoveRows();
        emit countChanged();
        changed = true;
    }

    // Small differences are left as they are. With one clear one all are put in order
    bool wrong = false;
    double weakest = 0;
    for (const Entry &entry : qAsConst(m_entries)) {
        wrong = wrong || entry.signal > weakest + clearlyStronger;
        weakest = qMin(weakest, entry.signal);
    }
    for (int row = 0; wrong && row < m_entries.size(); row++) {
        int strongest = row;
        for (int other = row + 1; other < m_entries.size(); other++) {
            if (m_entries.at(other).signal > m_entries.at(strongest).signal)
                strongest = other;
        }
        if (strongest == row)
            continue;
        beginMoveRows(QModelIndex(), strongest, strongest, QModelIndex(), row);
        m_entries.move(strongest, row);
        endMoveRows();
        changed = true;
    }
    if (!changed)
        return;
    emit moved();
    if (!m_entries.isEmpty())
        emit dataChanged(index(0), index(m_entries.size() - 1));
}

int DeviceList::indexOf(const QString &address) const {
    for (int row = 0; row < m_entries.size(); row++) {
        if (m_entries.at(row).device.address().toString() == address)
            return row;
    }
    return -1;
}
