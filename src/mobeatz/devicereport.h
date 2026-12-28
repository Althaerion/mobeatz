#ifndef MOBEATZ_DEVICEREPORT_H
#define MOBEATZ_DEVICEREPORT_H

#include <QBluetoothUuid>
#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QLowEnergyService>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimer>

/**
 * All Bluetooth services of a trainer, also unknown ones, as its driver reads them while it connects. Only listens: it
 * asks the trainer for nothing.
 *
 * A service may need longer than the others or never finish. So the report is made when all are through, or when nothing
 * has happened for a while, and again when a late one comes. After a reconnection a service keeps what was read before
 * until it is read again.
 */
class DeviceReport : public QObject {
    Q_OBJECT
  public:
    explicit DeviceReport(int patienceMs = 10000);

    /** What the trainer has, and those of them that the driver reads. Called after each search for services. */
    void watch(const QList<QBluetoothUuid> &found, const QList<QLowEnergyService *> &read);
    /** Makes the report now, if the driver is still reading. */
    void finish();

    /** Whether there are services, read or not. */
    bool isEmpty() const { return m_services.isEmpty(); }
    /** The report, empty until it is made. {"services": [{"uuid", "state": "read", "unfinished", "failed" or "skipped" by
        the driver, "characteristics": [{"uuid", "handle", "properties", "value", "descriptors": [{"uuid", "value"}]}]}]}.
        The values are hexadecimal and can be serial numbers: not for the log and not for test data. */
    const QByteArray &json() const { return m_json; }
    int services() const { return m_services.size(); }
    /** How many of them have not been read to the end. */
    int incomplete() const;

  signals:
    /** There is a new report. */
    void made();

  private:
    void follow(QLowEnergyService *service, QLowEnergyService::ServiceState state);
    void make();

    QMap<QString, QJsonObject> m_services; // by UUID, so that the same services make the same report
    QSet<QLowEnergyService *> m_open;      // the driver waits for them
    QByteArray m_json;
    QTimer m_patience;
};

#endif // MOBEATZ_DEVICEREPORT_H
