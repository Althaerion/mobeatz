#ifndef MOBEATZ_TRAINERSERVICES_H
#define MOBEATZ_TRAINERSERVICES_H

#include <QBluetoothUuid>
#include <QLowEnergyController>
#include <QLowEnergyService>
#include <QLowEnergyServiceData>
#include <QScopedPointer>

// The services of a trainer, made up. They belong to a controller in the peripheral role: one that is connected to a
// trainer needs a trainer. The test says when each one is read.
class TrainerServices {
    using Characteristic = QLowEnergyCharacteristic;
    QScopedPointer<QLowEnergyController> m_controller{QLowEnergyController::createPeripheral()}; // before the services

  public:
    static constexpr char vendorUuid[] = "0b2c1d5e-7a10-4c3b-9f00-00a1b2c3d4e5";
    static constexpr char vendorCommandsUuid[] = "0b2c1d5e-7a10-4c3b-9f01-00a1b2c3d4e5";
    QLowEnergyService *information =
        add(QBluetoothUuid(quint16(0x180A)), {characteristic(QBluetoothUuid(quint16(0x2A25)), Characteristic::Read, "SN-4711")});
    QLowEnergyService *fitness = add(QBluetoothUuid(quint16(0x1826)), {values()});
    QLowEnergyService *vendor =
        add(QBluetoothUuid(QString(vendorUuid)), {characteristic(QBluetoothUuid(QString(vendorCommandsUuid)),
                                                           Characteristic::Write | Characteristic::WriteNoResponse, QByteArray())});

    QList<QLowEnergyService *> all() const { return {information, fitness, vendor}; }
    static QList<QBluetoothUuid> uuids(const QList<QLowEnergyService *> &services) {
        QList<QBluetoothUuid> result;
        for (const QLowEnergyService *service : services)
            result.append(service->serviceUuid());
        return result;
    }
    static void read(QLowEnergyService *service) { emit service->stateChanged(QLowEnergyService::ServiceDiscovered); }
    static void lose(QLowEnergyService *service) { emit service->stateChanged(QLowEnergyService::InvalidService); }
    void readAll() {
        for (QLowEnergyService *service : all())
            read(service);
    }

  private:
    static QLowEnergyCharacteristicData characteristic(const QBluetoothUuid &uuid, Characteristic::PropertyTypes properties,
                                                       const QByteArray &value) {
        QLowEnergyCharacteristicData data;
        data.setUuid(uuid);
        data.setProperties(properties);
        data.setValue(value);
        data.setValueLength(0, 20);
        return data;
    }
    static QLowEnergyCharacteristicData values() {
        QLowEnergyCharacteristicData data =
            characteristic(QBluetoothUuid(quint16(0x2ACE)), Characteristic::Notify, QByteArray());
        data.addDescriptor(QLowEnergyDescriptorData(QBluetoothUuid::ClientCharacteristicConfiguration, QByteArray(2, 0)));
        return data;
    }
    QLowEnergyService *add(const QBluetoothUuid &uuid, const QList<QLowEnergyCharacteristicData> &characteristics) {
        QLowEnergyServiceData data;
        data.setType(QLowEnergyServiceData::ServiceTypePrimary);
        data.setUuid(uuid);
        data.setCharacteristics(characteristics);
        QLowEnergyService *service = m_controller->addService(data);
        service->setParent(m_controller.data());
        return service;
    }
};

#endif // MOBEATZ_TRAINERSERVICES_H
