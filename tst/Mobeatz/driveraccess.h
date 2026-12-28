#ifndef MOBEATZ_DRIVERACCESS_H
#define MOBEATZ_DRIVERACCESS_H

#include "devices/ftmsbike/ftmsbike.h"
#include "devices/ypooelliptical/ypooelliptical.h"

// The driver with its writes recorded instead of sent.
class RecordingElliptical : public ypooelliptical {
  public:
    QList<QByteArray> written;

  private:
    void writeCharacteristic(QLowEnergyCharacteristic *, QLowEnergyService *, uint8_t *data, uint8_t data_len,
                             const QString &, bool, bool) override {
        written.append(QByteArray(reinterpret_cast<const char *>(data), data_len));
    }
};

// Friend of the driver, the name comes from tst/Devices/TestTreadmillHeartRate.cpp. Extend this class instead of
// defining it in a second file: the test program may contain only one.
class TreadmillHeartRateTestAccess {
  public:
    static void selectMatrix(ypooelliptical &device) { device.selectMatrix(); }
    static void selectKettler(ypooelliptical &device) { device.KETTLER = true; }
    // Every mode besides MX_AS in which forceResistance() sends the FTMS op code.
    static QList<bool ypooelliptical::*> otherFtmsModes() {
        return {&ypooelliptical::E35,       &ypooelliptical::SCH_590E,         &ypooelliptical::SCH_411_510E,
                &ypooelliptical::KETTLER,   &ypooelliptical::CARDIOPOWER_EEGO, &ypooelliptical::MYELLIPTICAL,
                &ypooelliptical::SKANDIKA,  &ypooelliptical::DOMYOS,           &ypooelliptical::FEIER,
                &ypooelliptical::FTMS,      &ypooelliptical::SOLE_E25,         &ypooelliptical::TRUE_ELLIPTICAL};
    }
    static void select(ypooelliptical &device, bool ypooelliptical::*mode) { device.*mode = true; }
    static void forceResistance(ypooelliptical &device, resistance_t level) { device.forceResistance(level); }
    // The value of the Supported Resistance Level Range characteristic.
    static void feedResistanceRange(ypooelliptical &device, const QByteArray &value) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2AD6), value);
    }
    // An indication of the Fitness Machine Control Point.
    static void answer(ypooelliptical &device, const char *bytes) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2AD9), QByteArray::fromHex(bytes));
    }
    static void feedStatus(ftmsbike &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ADA), packet);
    }
    static void feedStatus(ypooelliptical &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ADA), packet);
    }
    static void feed(ftmsbike &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2AD2), packet);
    }
    static void loseConnection(ypooelliptical &device) {
        device.controllerStateChanged(QLowEnergyController::UnconnectedState);
    }
    static void feed(ypooelliptical &device, const QByteArray &packet) {
        device.processCharacteristic(QBluetoothUuid((quint16)0x2ACE), packet);
    }
    /** As in a replay: connected without a phone's Bluetooth. The test calls update() instead of the timer. */
    static void connectWithoutBluetooth(ypooelliptical &device) {
        device.rawRecorder.setReplaying();
        device.refresh->stop();
        device.initRequest = false;
        device.initDone = true;
        device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(), QStringLiteral("MX"), 0);
    }
    static void update(ypooelliptical &device) { device.update(); }
    /** A controller that is not connected, as after a lost connection. */
    static void breakConnection(ypooelliptical &device) {
        device.m_control = QLowEnergyController::createCentral(device.bluetoothDevice, &device);
    }
    /** Takes a trainer that the app connects off Bluetooth: it counts as connected, the test sends the packets. */
    static void replaceBluetooth(ypooelliptical &device) {
        device.m_control = nullptr; // still a child of the driver or left to its events
        device.rawRecorder.setReplaying();
        device.initRequest = false;
        device.initDone = true;
    }
    /** The search for services is over. The driver has already asked for these, there is no trainer to ask. */
    static void servicesFound(ypooelliptical &device, const QList<QLowEnergyService *> &services) {
        breakConnection(device);
        device.gattCommunicationChannelService = services;
        device.serviceScanDone();
    }
    static void restoreConnection(ypooelliptical &device) {
        delete device.m_control;
        device.m_control = nullptr;
    }
    static void setControlPoint(ypooelliptical &device, QLowEnergyService *service) {
        device.gattFTMSService = service;
        device.gattFTMSWriteCharControlPointId = service->characteristics().constFirst();
    }
    // The services of the trainer are known, besides the one of setControlPoint() none with a control point.
    static void servicesDiscovered(ypooelliptical &device) {
        device.firstStateChanged = 1; // no virtual device
        device.stateChanged(QLowEnergyService::ServiceDiscovered);
        device.descriptorWritten(QLowEnergyDescriptor(), QByteArray());
    }
};

#endif // MOBEATZ_DRIVERACCESS_H
