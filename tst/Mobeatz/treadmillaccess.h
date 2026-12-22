#ifndef MOBEATZ_TREADMILLACCESS_H
#define MOBEATZ_TREADMILLACCESS_H

#include "devices/horizontreadmill/horizontreadmill.h"

// Friend of the driver, the name comes from tst/Devices/TestHorizonTreadmillHeartRate.cpp (see driveraccess.h).
class HorizonTreadmillHeartRateTestAccess {
  public:
    static void feed(horizontreadmill &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ACE), packet);
    }
    static void feedTreadmillData(horizontreadmill &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ACD), packet);
    }
    static void setControlPoint(horizontreadmill &device, QLowEnergyService *service) {
        device.gattFTMSService = service;
        device.gattWriteCharControlPointId = service->characteristics().constFirst();
    }
};

#endif // MOBEATZ_TREADMILLACCESS_H
