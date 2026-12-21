#ifndef MOBEATZ_DRIVERACCESS_H
#define MOBEATZ_DRIVERACCESS_H

#include "devices/ypooelliptical/ypooelliptical.h"

// Friend of the driver, the name comes from tst/Devices/TestTreadmillHeartRate.cpp. Extend this class instead of
// defining it in a second file: the test program may contain only one.
class TreadmillHeartRateTestAccess {
  public:
    static void selectMatrix(ypooelliptical &device) { device.MX_AS = true; }
    static void feed(ypooelliptical &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ACE), packet);
    }
};

#endif // MOBEATZ_DRIVERACCESS_H
