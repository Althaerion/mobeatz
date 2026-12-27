#ifndef YPOOELLIPTICAL_H
#define YPOOELLIPTICAL_H

#include <QBluetoothDeviceDiscoveryAgent>
#include <QtBluetooth/qlowenergyadvertisingdata.h>
#include <QtBluetooth/qlowenergyadvertisingparameters.h>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergycharacteristicdata.h>
#include <QtBluetooth/qlowenergycontroller.h>
#include <QtBluetooth/qlowenergydescriptordata.h>
#include <QtBluetooth/qlowenergyservice.h>
#include <QtBluetooth/qlowenergyservicedata.h>
#include <QtCore/qbytearray.h>

#ifndef Q_OS_ANDROID
#include <QtCore/qcoreapplication.h>
#else
#include <QtGui/qguiapplication.h>
#endif
#include <QtCore/qlist.h>
#include <QtCore/qmutex.h>
#include <QtCore/qscopedpointer.h>
#include <QtCore/qtimer.h>

#include <QDateTime>
#include <QObject>
#include <QString>

#include "devices/elliptical.h"
#include "virtualdevices/virtualbike.h"
#include "virtualdevices/virtualtreadmill.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class ypooelliptical : public elliptical {
    Q_OBJECT
  public:
    ypooelliptical(bool noWriteResistance = false, bool noHeartService = false, int8_t bikeResistanceOffset = 4,
                   double bikeResistanceGain = 1.0);
    bool connected() override;
    double minStepInclination() override;
    resistance_t maxResistance() override;
    bool canSetResistance() override { return !mxWithoutControlPoint; }
    bool inclinationSeparatedFromResistance() override;
    bool inclinationAvailableByHardware() override;

  private:
    // The heart rate regression tests feed notifications by UUID: a QLowEnergyCharacteristic with a UUID cannot
    // be created without a controller. They also select the FTMS elliptical mode (FTMS).
    friend class TreadmillHeartRateTestAccess;
    friend class RawReplay; // Mobeatz: feeds a recording
    void processCharacteristic(const QBluetoothUuid &uuid, const QByteArray &newValue);

    // virtual: the Mobeatz tests record the sent bytes
    virtual void writeCharacteristic(QLowEnergyCharacteristic* characteristic, QLowEnergyService *service, uint8_t *data, uint8_t data_len, const QString &info, bool disable_log = false,
                             bool wait_for_response = false);
    void startDiscover();
    uint16_t watts();
    void forceResistance(resistance_t requestResistance);
    void forceInclination(double inclination);
    void evaluateStepCount();

    QTimer *refresh;

    QList<QLowEnergyService *> gattCommunicationChannelService;
    QLowEnergyCharacteristic gattWriteCharControlPointId;
    QLowEnergyService *gattCustomService = nullptr;

    QLowEnergyCharacteristic gattFTMSWriteCharControlPointId;
    QLowEnergyService *gattFTMSService = nullptr;

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    QDateTime lastRefreshCharacteristicChanged2AD2 = QDateTime::currentDateTime();
    QDateTime lastStrideCountChanged = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;
    uint16_t lastStrideCount = 0;
    int8_t bikeResistanceOffset = 4;
    double bikeResistanceGain = 1.0;
    const uint8_t max_resistance = 72; // 24;
    const uint8_t default_resistance = 6;
    metric instantCadence;
    // MX_AS: the levels the trainer accepts, as far as it reports them
    resistance_t mxMinResistance = 1;
    resistance_t mxMaxResistance = 25; // the highest level of the known consoles, for a trainer without a range
    // Tenths of a level in one byte, as QZ sends them to all other FTMS trainers, end at level 25
    static constexpr resistance_t oneByteMaxResistance = 25;
    bool tenthsInOneByte() const;
    // MX_AS: the format of the resistance command on this connection. Some trainers may refuse 16 bit and take the
    // one byte of the other devices
    bool mxOneByte = false;
    bool mxWithoutControlPoint = false; // MX_AS: it sends its values, but takes no commands
    bool mxFormatSettled = false;        // accepted once, or both refused
    resistance_t mxAwaitingAnswer = -1;  // the level sent last, -1 once it was answered
    resistance_t mxRepeatResistance = -1; // refused, to be sent again in one byte
    void resistanceAnswered(bool accepted);
    void selectMatrix();

    bool initDone = false;
    bool initRequest = false;

    bool noWriteResistance = false;
    bool noHeartService = false;

    uint8_t counterPoll = 0;
    bool SCH_590E = false;
    bool SCH_411_510E = false;
    bool E35 = false;
    bool KETTLER = false;
    bool CARDIOPOWER_EEGO = false;
    bool MYELLIPTICAL = false;
    bool SKANDIKA = false;
    bool DOMYOS = false;
    bool FEIER = false;
    bool MX_AS = false;
    bool TRUE_ELLIPTICAL = false;
    bool FTMS = false;
    bool SOLE_E25 = false;
    bool GYMSTICK_GX60 = false;

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  Q_SIGNALS:
    void disconnected();
    void debug(QString string);

  public slots:
    void deviceDiscovered(const QBluetoothDeviceInfo &device);

  private slots:

    void characteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void characteristicWritten(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorWritten(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void characteristicRead(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
    void descriptorRead(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);
    void stateChanged(QLowEnergyService::ServiceState state);
    void controllerStateChanged(QLowEnergyController::ControllerState state);

    void serviceDiscovered(const QBluetoothUuid &gatt);
    void serviceScanDone(void);
    void update();
    void error(QLowEnergyController::Error err);
    void errorService(QLowEnergyService::ServiceError);
    void changeInclinationRequested(double grade, double percentage);
    // void ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
};

#endif // YPOOELLIPTICAL_H
