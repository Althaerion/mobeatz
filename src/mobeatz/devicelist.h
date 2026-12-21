#ifndef MOBEATZ_DEVICELIST_H
#define MOBEATZ_DEVICELIST_H

#include <QAbstractListModel>
#include <QBluetoothDeviceInfo>
#include <QVector>

#include <functional>

/**
 * The devices of one kind nearby, the strongest signal first. The signal is smoothed over some seconds, and the order
 * changes only when a device is clearly stronger. Times are in ms, from any fixed start.
 */
class DeviceList : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    /** While a finger is on the list nothing moves and nothing goes away. */
    Q_PROPERTY(bool frozen MEMBER m_frozen NOTIFY frozenChanged)

  public:
    enum Role { AddressRole = Qt::UserRole + 1, NameRole, SignalRole, BarsRole, SameNameRole };

    explicit DeviceList(std::function<bool(const QBluetoothDeviceInfo &)> belongs, QObject *parent = nullptr);

    int count() const { return m_entries.size(); }
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QStringList addresses() const;
    /** The latest advertisement of this device, an invalid one if it is not in the list. */
    QBluetoothDeviceInfo device(const QString &address) const;

    /** Takes an advertisement. New devices go to the end, so nothing moves. */
    void seen(const QBluetoothDeviceInfo &device, qint64 now);
    /** Sorts and drops the devices that are gone. */
    void tidy(qint64 now);

  signals:
    void countChanged();
    void frozenChanged();
    /** Rows moved or went away: a tap right now may be meant for another row. */
    void moved();

  private:
    struct Entry {
        QBluetoothDeviceInfo device;
        double signal; // dBm, smoothed
        qint64 lastSeen;
    };
    int indexOf(const QString &address) const;

    std::function<bool(const QBluetoothDeviceInfo &)> m_belongs;
    QVector<Entry> m_entries;
    bool m_frozen = false;
};

#endif // MOBEATZ_DEVICELIST_H
