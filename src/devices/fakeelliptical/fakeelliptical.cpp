#include "fakeelliptical.h"
#include "virtualdevices/virtualbike.h"
#include "homeform.h"
#include "mobeatz/livestate.h"
#include <QBluetoothLocalDevice>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QMetaEnum>
#include <QSettings>
#include <QThread>
#include <math.h>
#ifdef Q_OS_ANDROID
#include "keepawakehelper.h"
#include <QLowEnergyConnectionParameters>
#endif
#include <chrono>

using namespace std::chrono_literals;

fakeelliptical::fakeelliptical(bool noWriteResistance, bool noHeartService, bool noVirtualDevice) {
    m_watt.setType(metric::METRIC_WATT, deviceType());
    Speed.setType(metric::METRIC_SPEED);
    refresh = new QTimer(this);
    this->noWriteResistance = noWriteResistance;
    this->noHeartService = noHeartService;
    this->noVirtualDevice = noVirtualDevice;
    initDone = false;
    setProperty(LiveState::simulatedProperty, true);
    evaluation.enable();
    connect(refresh, &QTimer::timeout, this, &fakeelliptical::update);
    refresh->start(200ms);

    QTimer::singleShot(5000, this, []() {
        if (homeform::singleton()) {
            homeform::singleton()->setToastRequested(
                QCoreApplication::translate("main", "Fake device (%1) is active. If this was unintentional, disable it in Settings.")
                    .arg(QCoreApplication::translate("main", "Elliptical")));
        }
    });
}

void fakeelliptical::update() {
    const double speedUp = qBound(0.0, QSettings().value(QStringLiteral("mobeatz/simulation_speed"), 1).toDouble(), 100.0);
    const QDateTime now = QDateTime::currentDateTime();
    advance(lastRefreshCharacteristicChanged.msecsTo(now) / 1000.0 * speedUp);
    lastRefreshCharacteristicChanged = now;
    rawRecorder.packet(QBluetoothUuid(quint16(0x2ACE)), QByteArray::number(elapsed.value())); // TEMPORARY, gap check

    if (Cadence.value() > 0) {
        CrankRevs++;
        LastCrankEventTime += (uint16_t)(1024.0 / (((double)(Cadence.value())) / 60.0));
    }

    // ******************************************* virtual bike init *************************************
    if (!firstStateChanged && !this->hasVirtualDevice() && !noVirtualDevice
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        && !h
#endif
#endif
    ) {
        QSettings settings;
        bool virtual_device_enabled =
            settings.value(QZSettings::virtual_device_enabled, QZSettings::default_virtual_device_enabled).toBool();
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        bool cadence =
            settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
        bool ios_peloton_workaround =
            settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
        if (ios_peloton_workaround && cadence) {
            qDebug() << "ios_peloton_workaround activated!";
            h = new lockscreen();
            h->virtualbike_ios();
        } else
#endif
#endif
            if (virtual_device_enabled) {
            emit debug(QStringLiteral("creating virtual bike interface..."));
            auto virtualBike = new virtualbike(this, noWriteResistance, noHeartService);
            connect(virtualBike, &virtualbike::changeInclination, this, &fakeelliptical::changeInclinationRequested);
            connect(virtualBike, &virtualbike::ftmsCharacteristicChanged, this,
                    &fakeelliptical::ftmsCharacteristicChanged);
            this->setVirtualDevice(virtualBike, VIRTUAL_DEVICE_MODE::PRIMARY);
        }
    }
    if (!firstStateChanged)
        emit connectedAndDiscovered();
    firstStateChanged = 1;
    // ********************************************************************************************************

    if (!noVirtualDevice) {
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        bool cadence =
            settings.value(QZSettings::bike_cadence_sensor, QZSettings::default_bike_cadence_sensor).toBool();
        bool ios_peloton_workaround =
            settings.value(QZSettings::ios_peloton_workaround, QZSettings::default_ios_peloton_workaround).toBool();
        if (ios_peloton_workaround && cadence && h && firstStateChanged) {
            h->virtualbike_setCadence(currentCrankRevolutions(), lastCrankEventTime());
            h->virtualbike_setHeartRate((uint8_t)metrics_override_heartrate());
        }
#endif
#endif
    }
}

void fakeelliptical::advance(double seconds) {
    simulationTime += seconds;
    while (simulationTime >= 1) {
        simulationTime -= 1;
        simulateSecond();
    }
}

// Sets what a driver takes from the packets and what elliptical::update_metrics() counts by the real clock
void fakeelliptical::simulateSecond() {
    if (requestResistance != -1) {
        simulation.setResistance(requestResistance);
        requestResistance = -1;
    }
    simulation.advance(paused);

    Resistance = evaluation.sentResistance(simulation.resistance());
    Cadence = evaluation.sentCadence(simulation.cadence());
    Speed = simulation.speed();
    m_watt = evaluation.sentPower(simulation.power());
    Heart = qRound(simulation.heart());
    METS = calculateMETS();
    WattKg = m_watt.value() / QSettings().value(QZSettings::weight, QZSettings::default_weight).toFloat();
    if (paused)
        return;

    elapsed += 1;
    moving += 1;
    Distance += Speed.value() / 3600.0;
    m_jouls += m_watt.value();
    // As QZ does with the pulse, but added up: a new training starts at 0 without a special case
    KCal += metric::calculateKCalfromHR(Heart.value(), 1);
    WeightLoss = metric::calculateWeightLoss(KCal.value());
}

void fakeelliptical::clearStats() {
    elliptical::clearStats();
    simulation.restart();
}

void fakeelliptical::ftmsCharacteristicChanged(const QLowEnergyCharacteristic &characteristic,
                                               const QByteArray &newValue) {
    QByteArray b = newValue;
    qDebug() << "routing FTMS packet to the bike from virtualbike" << characteristic.uuid() << newValue.toHex(' ');
}

void fakeelliptical::changeInclinationRequested(double grade, double percentage) {
    if (percentage < 0)
        percentage = 0;
    changeInclination(grade, percentage);
}

bool fakeelliptical::connected() { return true; }
