#ifndef MOBEATZ_BIKERIDE_H
#define MOBEATZ_BIKERIDE_H

#include "Tools/testsettings.h"
#include "bikesimulation.h"
#include "bodydata.h"
#include "devices/bike.h"
#include "livestate.h"
#include "resistancecontrol.h"

#include <QBluetoothDeviceInfo>
#include <functional>
#include <gtest/gtest.h>

/** A bike whose power follows from level and cadence as the test says. The person turns the knob. */
class TestBike : public bike {
  public:
    explicit TestBike(const char *name = "BIKE 1") {
        bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QLatin1String(name), 0);
        m_watt.setType(metric::METRIC_WATT, deviceType());
    }
    std::function<double(double level, double cadence)> curve = &BikeSimulation::powerAt;
    double level = 30, cadence = 85;
    int highest = 100;
    bool online = true, sendsLevel = true;
    QList<int> asked;

    bool connected() override { return online; }
    resistance_t maxResistance() override { return highest; }
    uint16_t watts() override { return uint16_t(m_watt.value()); }
    void changeResistance(resistance_t level) override { asked.append(level); }
    /** One packet, in whole numbers as they are sent. */
    void send() {
        const double rpm = qRound(cadence);
        Cadence.setValue(rpm);
        if (sendsLevel)
            Resistance.setValue(level);
        m_watt.setValue(rpm > 0 ? qRound(curve(level, rpm)) : 0);
        Speed.setValue(rpm > 0 ? 25 : 0);
        elapsed.setValue(++m_seconds);
    }

  private:
    int m_seconds = 0;
};

/** Rides with an FTP of 200 W and the Stufenvorschlag switched on. */
class BikeRide : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzLevelSuggestion")};
    LiveState live;
    LevelSuggestion &suggestion = *live.levelSuggestion();
    TestBike bike;
    TestBike *ridden = &bike;
    qint64 now = 0;

    BikeRide() {
        settings.qsettings.clear();
        switchOn("levelSuggestion", true);
        settings.activate();
        BodyData().saveFtp(QStringLiteral("200"));
    }
    void switchOn(const char *function, bool on) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/") + QLatin1String(function), on);
        settings.qsettings.sync();
    }
    /** As MobeatzApp does it, five times a second. */
    void tick(LiveState &live, bluetoothdevice *device) {
        now += 200;
        live.update(device);
        live.levelSuggestion()->update(live, device, now);
    }
    void ride(int seconds) {
        for (int i = 0; i < seconds; i++) {
            ridden->send();
            for (int part = 0; part < 5; part++)
                tick(live, ridden);
        }
    }
    void ride(int seconds, double level, double cadence) {
        ridden->level = level;
        ridden->cadence = cadence;
        ride(seconds);
    }
    /** So much of a ride that it knows the levels from about 20 to 50. */
    void learn() {
        for (const double level : {20, 28, 36, 46})
            for (const double cadence : {70, 85})
                ride(20, level, cadence);
    }
    /** What the level gives at the cadence in relation to the target. */
    double reached(double cadence) {
        return ridden->curve(suggestion.targetLevel(), cadence) / live.cycling()->targetPower();
    }
};

#endif // MOBEATZ_BIKERIDE_H
