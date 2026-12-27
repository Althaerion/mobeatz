#ifndef FAKEELLIPTICAL_H
#define FAKEELLIPTICAL_H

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
#include "mobeatz/ellipticalsimulation.h"

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif

class fakeelliptical : public elliptical {
    Q_OBJECT
  public:
    fakeelliptical(bool noWriteResistance, bool noHeartService, bool noVirtualDevice);
    bool connected() override;
    void clearStats() override;

    /** Mobeatz: lets the simulated person train for the given time, however long that takes in reality. */
    void advance(double seconds);
    /** Mobeatz: the simulated person sets the level at the trainer. What the app has asked for before is over. */
    void pressResistance(double level) {
        requestResistance = -1;
        simulation.setResistance(level);
    }
    /** Mobeatz: another person, see EllipticalSimulation. */
    void setPerson(double cadence, double pulseDelay) { simulation.setPerson(cadence, pulseDelay); }

  public Q_SLOTS:
    // Mobeatz: the pulse comes from the simulation, not from a belt
    void heartRate(uint8_t heart) override { Q_UNUSED(heart) }

  private:
    void simulateSecond();
    EllipticalSimulation simulation;
    double simulationTime = 0; // passed, but not simulated yet

    QTimer *refresh;

    uint8_t sec1Update = 0;
    QByteArray lastPacket;
    QDateTime lastRefreshCharacteristicChanged = QDateTime::currentDateTime();
    QDateTime lastGoodCadence = QDateTime::currentDateTime();
    uint8_t firstStateChanged = 0;

    bool initDone = false;
    bool initRequest = false;

    bool noWriteResistance = false;
    bool noHeartService = false;
    bool noVirtualDevice = false;

    uint16_t oldLastCrankEventTime = 0;
    uint16_t oldCrankRevs = 0;

#ifdef Q_OS_IOS
    lockscreen *h = 0;
#endif

  signals:
    void disconnected();
    void debug(QString string);

  private slots:
    void changeInclinationRequested(double grade, double percentage);
    void update();

    void ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue);
};

#endif // FAKEELLIPTICAL_H
