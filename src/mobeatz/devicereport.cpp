#include "devicereport.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace {
const QString uuidKey = QStringLiteral("uuid"), stateKey = QStringLiteral("state"), valueKey = QStringLiteral("value");
const QString readToTheEnd = QStringLiteral("read"), unfinished = QStringLiteral("unfinished");
const QString failed = QStringLiteral("failed"), skipped = QStringLiteral("skipped");

QString text(const QBluetoothUuid &uuid) {
    bool isShort;
    const quint16 number = uuid.toUInt16(&isShort);
    return isShort ? QStringLiteral("%1").arg(number, 4, 16, QLatin1Char('0')) : uuid.toString(QUuid::WithoutBraces);
}

QString text(const QByteArray &value) { return QString::fromLatin1(value.toHex()); }

QJsonArray names(QLowEnergyCharacteristic::PropertyTypes properties) {
    static const QPair<QLowEnergyCharacteristic::PropertyType, QString> all[] = {
        {QLowEnergyCharacteristic::Broadcasting, QStringLiteral("broadcast")},
        {QLowEnergyCharacteristic::Read, QStringLiteral("read")},
        {QLowEnergyCharacteristic::WriteNoResponse, QStringLiteral("writeWithoutResponse")},
        {QLowEnergyCharacteristic::Write, QStringLiteral("write")},
        {QLowEnergyCharacteristic::Notify, QStringLiteral("notify")},
        {QLowEnergyCharacteristic::Indicate, QStringLiteral("indicate")},
        {QLowEnergyCharacteristic::WriteSigned, QStringLiteral("writeSigned")},
        {QLowEnergyCharacteristic::ExtendedProperty, QStringLiteral("extended")},
    };
    QJsonArray result;
    for (const auto &property : all)
        if (properties & property.first)
            result.append(property.second);
    return result;
}

// Only what Qt already has
QJsonObject describe(const QLowEnergyService &service) {
    QJsonArray characteristics;
    for (const QLowEnergyCharacteristic &characteristic : service.characteristics()) {
        QJsonArray descriptors;
        for (const QLowEnergyDescriptor &descriptor : characteristic.descriptors())
            descriptors.append(QJsonObject{{uuidKey, text(descriptor.uuid())}, {valueKey, text(descriptor.value())}});
        characteristics.append(QJsonObject{
            {uuidKey, text(characteristic.uuid())},
            {QStringLiteral("handle"), int(characteristic.handle())},
            {QStringLiteral("properties"), names(characteristic.properties())},
            {valueKey, text(characteristic.value())},
            {QStringLiteral("descriptors"), descriptors},
        });
    }
    return {{stateKey, readToTheEnd}, {QStringLiteral("characteristics"), characteristics}};
}
} // namespace

DeviceReport::DeviceReport(int patienceMs) {
    m_patience.setSingleShot(true);
    m_patience.setInterval(patienceMs);
    connect(&m_patience, &QTimer::timeout, this, &DeviceReport::make);
}

void DeviceReport::watch(const QList<QBluetoothUuid> &found, const QList<QLowEnergyService *> &read) {
    m_open.clear();
    for (const QBluetoothUuid &uuid : found)
        if (!m_services.contains(text(uuid)))
            m_services[text(uuid)] = {{stateKey, skipped}};
    for (QLowEnergyService *service : read) {
        if (!service) // Qt has none for it
            continue;
        // The drivers keep the ones of earlier connections, which are invalid. The new one comes after them
        m_open.insert(service);
        connect(service, &QLowEnergyService::stateChanged, this,
                [this, service](QLowEnergyService::ServiceState state) { follow(service, state); });
    }
    m_patience.start();
    for (QLowEnergyService *service : read)
        if (service)
            follow(service, service->state());
}

void DeviceReport::follow(QLowEnergyService *service, QLowEnergyService::ServiceState state) {
    QJsonObject &entry = m_services[text(service->serviceUuid())];
    const bool ends = state == QLowEnergyService::ServiceDiscovered || state == QLowEnergyService::InvalidService;
    if (state == QLowEnergyService::ServiceDiscovered)
        entry = describe(*service);
    else if (entry[stateKey] != readToTheEnd)
        entry[stateKey] = ends ? failed : unfinished;
    if (!ends)
        return;
    m_open.remove(service);
    if (m_open.isEmpty())
        make();
    else
        m_patience.start();
}

void DeviceReport::finish() {
    if (!m_open.isEmpty())
        make();
}

int DeviceReport::incomplete() const {
    int count = 0;
    for (const QJsonObject &service : m_services)
        count += service[stateKey] != readToTheEnd;
    return count;
}

void DeviceReport::make() {
    m_patience.stop();
    if (m_services.isEmpty())
        return;
    QJsonArray services;
    for (auto service = m_services.constBegin(); service != m_services.constEnd(); ++service) {
        QJsonObject entry = service.value();
        entry[uuidKey] = service.key();
        services.append(entry);
    }
    const QJsonObject report{{QStringLiteral("services"), services}};
    const QByteArray json = QJsonDocument(report).toJson(QJsonDocument::Compact);
    if (json == m_json)
        return;
    m_json = json;
    emit made();
}
