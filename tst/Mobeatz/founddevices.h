#ifndef MOBEATZ_FOUNDDEVICES_H
#define MOBEATZ_FOUNDDEVICES_H

#include "Tools/testsettings.h"
#include "qzsettings.h"

#include <QBluetoothAddress>
#include <QBluetoothDeviceInfo>
#include <QBluetoothUuid>

/** An advertisement as Android reports it. The addresses in the tests are invented. */
inline QBluetoothDeviceInfo foundTrainer(const char *address, int rssi = -60, const char *name = "MX-AS 1234") {
    QBluetoothDeviceInfo device(QBluetoothAddress(QLatin1String(address)), QLatin1String(name), 0);
    device.setServiceUuids(QVector<QBluetoothUuid>{QBluetoothUuid(quint16(0x1826))});
    device.setRssi(qint16(rssi));
    return device;
}

inline QBluetoothDeviceInfo foundBelt(const char *address, int rssi = -60, const char *name = "Polar H10 TEST") {
    QBluetoothDeviceInfo device(QBluetoothAddress(QLatin1String(address)), QLatin1String(name), 0);
    device.setServiceUuids(QVector<QBluetoothUuid>{QBluetoothUuid(QBluetoothUuid::HeartRate)});
    device.setRssi(qint16(rssi));
    return device;
}

/** Empty settings, and the drivers offer no virtual device to other apps. */
inline void activateForDevices(TestSettings &settings) {
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    settings.qsettings.setValue(QZSettings::dircon_yes, false);
    settings.qsettings.sync();
    settings.activate();
}

#endif // MOBEATZ_FOUNDDEVICES_H
