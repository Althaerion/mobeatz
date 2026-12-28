#ifndef MOBEATZ_TREADMILLACCESS_H
#define MOBEATZ_TREADMILLACCESS_H

#include "devices/horizontreadmill/horizontreadmill.h"

// Friend of the driver, the name comes from tst/Devices/TestHorizonTreadmillHeartRate.cpp (see driveraccess.h).
class HorizonTreadmillHeartRateTestAccess {
  public:
    static void feed(horizontreadmill &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ACE), packet);
    }
    static void feedStatus(horizontreadmill &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ADA), packet);
    }
    static void feedTreadmillData(horizontreadmill &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ACD), packet);
    }
    /** Takes a trainer that the app connects off Bluetooth: it counts as connected, the test sends the packets. */
    static void replaceBluetooth(horizontreadmill &device) {
        device.m_control = nullptr; // still a child of the driver or left to its events
        device.rawRecorder.setReplaying();
        device.initRequest = false;
        device.initDone = true;
    }
    /** The search for services is over. The driver has already asked for these, there is no trainer to ask. */
    static void servicesFound(horizontreadmill &device, const QList<QLowEnergyService *> &services) {
        device.m_control = QLowEnergyController::createCentral(device.bluetoothDevice, &device);
        device.gattCommunicationChannelService = services;
        device.serviceScanDone();
    }
    static void setControlPoint(horizontreadmill &device, QLowEnergyService *service) {
        device.gattFTMSService = service;
        device.gattWriteCharControlPointId = service->characteristics().constFirst();
    }
};

#endif // MOBEATZ_TREADMILLACCESS_H
