#include "Tools/testsettings.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "driveraccess.h"
#include "driverdatetime.h"
#include "qzsettings.h"
#include "trainerdriver.h"
#include "treadmillaccess.h"

#include <QBluetoothAddress>
#include <gtest/gtest.h>

namespace {

void append16(QByteArray &packet, int value) {
    packet.append(char(value & 0xFF));
    packet.append(char(value >> 8));
}

// Cross Trainer Data of an elliptical, all values made up. A negative value leaves its field out.
QByteArray crossTrainerData(int stepsPerMinute, int watt, int resistance = 12, int strides = -1) {
    int flags = 0;
    QByteArray fields;
    append16(fields, 800); // 8 km/h
    if (stepsPerMinute >= 0) {
        flags |= 1 << 3;
        append16(fields, stepsPerMinute);
        append16(fields, stepsPerMinute);
    }
    if (strides >= 0) {
        flags |= 1 << 4;
        append16(fields, strides);
    }
    if (resistance >= 0) {
        flags |= 1 << 7;
        append16(fields, resistance);
    }
    if (watt >= 0) {
        flags |= 1 << 8;
        append16(fields, watt);
    }
    QByteArray packet;
    append16(packet, flags);
    packet.append(char(0));
    return packet + fields + QByteArray(2, 0);
}

const int weight = 75;

struct Expected {
    Evaluation::Mode mode;
    double cadence;
    double watt;
};

} // namespace

class MobeatzEvaluationTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzEvaluation")};
    qint64 now = 1750000000000;

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::weight, weight);
        settings.activate();
        DriverDateTime::setReplayTime(now);
    }
    void TearDown() override { DriverDateTime::setReplayTime(0); }

    static void connectAs(bluetoothdevice &device, const QString &address = QString()) {
        device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(address), QStringLiteral("MX-AS 1"), 0);
    }
    void matrix(ypooelliptical &device, const QString &address = QStringLiteral("11:22:33:44:55:66")) {
        connectAs(device, address);
        TreadmillHeartRateTestAccess::selectMatrix(device);
        device.evaluation.enable();
    }
    void treadmillDriver(horizontreadmill &device, const QString &address = QStringLiteral("11:22:33:44:55:66")) {
        connectAs(device, address);
        device.evaluation.enable();
    }

    static void feed(ypooelliptical &device, const QByteArray &packet) {
        TreadmillHeartRateTestAccess::feed(device, packet);
    }
    static void feed(horizontreadmill &device, const QByteArray &packet) {
        HorizonTreadmillHeartRateTestAccess::feed(device, packet);
    }
    // A second as with a trainer: one packet and five times the timer of the driver
    template <class Device> void second(Device &device, const QByteArray &packet) {
        feed(device, packet);
        for (int i = 0; i < 5; i++) {
            DriverDateTime::setReplayTime(now += 200);
            QMetaObject::invokeMethod(&device, "update", Qt::DirectConnection);
        }
    }
    template <class Device> void seconds(Device &device, const QByteArray &packet, int count) {
        for (int i = 0; i < count; i++)
            second(device, packet);
    }
};

// ---- Elliptical driver (MX-AS)

TEST_F(MobeatzEvaluationTest, ConvertsTheValuesOfAMatrixEllipticalInEveryMode) {
    ypooelliptical device;
    matrix(device);
    for (const Expected &expected : {Expected{Evaluation::Automatic, 55, 148}, {Evaluation::CadenceHalved, 27.5, 148},
                                     {Evaluation::PowerHalved, 55, 74}, {Evaluation::BothHalved, 27.5, 74},
                                     {Evaluation::RawValues, 110, 148}, {Evaluation::Automatic, 55, 148}}) {
        device.evaluation.setMode(expected.mode);
        seconds(device, crossTrainerData(110, 148), 2);
        EXPECT_DOUBLE_EQ(expected.cadence, device.currentCadence().value()) << expected.mode;
        EXPECT_DOUBLE_EQ(expected.watt, device.wattsMetric().value()) << expected.mode;
        EXPECT_DOUBLE_EQ(12, device.currentResistance().value()) << expected.mode;
        EXPECT_DOUBLE_EQ(110, device.evaluation.cadence().raw);
        EXPECT_DOUBLE_EQ(148, device.evaluation.power().raw);
        EXPECT_DOUBLE_EQ(12, device.evaluation.resistance().raw);
    }
}

TEST_F(MobeatzEvaluationTest, RawValuesIgnoreTheOldGainsAndTheOtherModesKeepThem) {
    settings.qsettings.setValue(QZSettings::watt_gain, 0.5);
    settings.qsettings.setValue(QZSettings::watt_max, 100);
    settings.qsettings.setValue(QZSettings::cadence_gain, 2.0);
    settings.qsettings.setValue(QZSettings::cadence_offset, 4.0);
    settings.qsettings.setValue(QZSettings::speed_gain, 1.5);
    ypooelliptical device;
    matrix(device);
    second(device, crossTrainerData(110, 148));
    EXPECT_DOUBLE_EQ(114, device.currentCadence().value());
    EXPECT_DOUBLE_EQ(74, device.wattsMetric().value());
    EXPECT_DOUBLE_EQ(12, device.currentSpeed().value());

    device.evaluation.setMode(Evaluation::BothHalved);
    second(device, crossTrainerData(110, 148));
    EXPECT_DOUBLE_EQ(57, device.currentCadence().value());
    EXPECT_DOUBLE_EQ(37, device.wattsMetric().value());

    device.evaluation.setMode(Evaluation::RawValues);
    second(device, crossTrainerData(110, 148));
    EXPECT_DOUBLE_EQ(110, device.currentCadence().value());
    EXPECT_DOUBLE_EQ(148, device.wattsMetric().value());
    EXPECT_DOUBLE_EQ(8, device.currentSpeed().value());
}

// The trainer may also count strides. The driver then computes the cadence a second time from the counter.
TEST_F(MobeatzEvaluationTest, TheStrideCounterDoesNotReplaceACorrectedCadence) {
    ypooelliptical device;
    matrix(device);
    int strides = 100;
    // 180 strides per minute, so 90 rpm by the counter and 55 by the sent rate. The driver uses the counter in every
    // second packet, always in the last one of these.
    const auto pedal = [&](int packets) {
        for (int i = 0; i < packets; i++) {
            DriverDateTime::setReplayTime(now += 1000);
            feed(device, crossTrainerData(110, 148, 12, strides += 3));
        }
    };
    pedal(13);
    EXPECT_DOUBLE_EQ(90, device.currentCadence().value()); // as in QZ
    device.evaluation.setMode(Evaluation::CadenceHalved);
    pedal(12);
    EXPECT_DOUBLE_EQ(27.5, device.currentCadence().value());
    device.evaluation.setMode(Evaluation::RawValues);
    pedal(12);
    EXPECT_DOUBLE_EQ(110, device.currentCadence().value());
}

TEST_F(MobeatzEvaluationTest, HalvesTheCadenceOfTheStrideCounterWhenNoRateIsSent) {
    ypooelliptical device;
    matrix(device);
    device.evaluation.setMode(Evaluation::CadenceHalved);
    for (int strides = 100; strides < 200; strides += 6) {
        feed(device, crossTrainerData(-1, 148, 12, strides));
        DriverDateTime::setReplayTime(now += 2000);
    }
    EXPECT_DOUBLE_EQ(45, device.currentCadence().value());
    EXPECT_EQ(Evaluation::Calculated, device.evaluation.cadence().source);
    EXPECT_TRUE(qIsNaN(device.evaluation.cadence().raw));
}

TEST_F(MobeatzEvaluationTest, KeepsWhatWasMeasuredBeforeTheChange) {
    ypooelliptical device;
    matrix(device);
    seconds(device, crossTrainerData(110, 200), 10);
    const double joules = device.jouls().value();
    EXPECT_DOUBLE_EQ(200, device.wattsMetric().average());
    device.evaluation.setMode(Evaluation::PowerHalved);
    EXPECT_DOUBLE_EQ(200, device.wattsMetric().average());
    EXPECT_DOUBLE_EQ(joules, device.jouls().value());
    seconds(device, crossTrainerData(110, 200), 10);
    EXPECT_DOUBLE_EQ(150, device.wattsMetric().average());
    EXPECT_DOUBLE_EQ(200, device.wattsMetric().max());
    EXPECT_NEAR(joules + 1000, device.jouls().value(), 1);
}

// ---- The same trainer through the treadmill driver

TEST_F(MobeatzEvaluationTest, TakesTheSentPowerInTheTreadmillDriverWhenItIsCorrected) {
    horizontreadmill device(false, false);
    treadmillDriver(device);
    const double calculated = treadmill::wattsCalc(weight, 8, 0);
    ASSERT_NE(148, calculated);
    for (const Expected &expected :
         {Expected{Evaluation::Automatic, 110, calculated}, {Evaluation::CadenceHalved, 55, calculated},
          {Evaluation::PowerHalved, 110, 74}, {Evaluation::BothHalved, 55, 74}, {Evaluation::RawValues, 110, 148},
          {Evaluation::Automatic, 110, calculated}}) {
        device.evaluation.setMode(expected.mode);
        seconds(device, crossTrainerData(110, 148), 2);
        EXPECT_DOUBLE_EQ(expected.cadence, device.currentCadence().value()) << expected.mode;
        EXPECT_DOUBLE_EQ(expected.watt, device.wattsMetric().value()) << expected.mode;
        EXPECT_EQ(expected.watt == calculated ? Evaluation::Calculated : Evaluation::Sent,
                  device.evaluation.power().source);
        EXPECT_DOUBLE_EQ(110, device.evaluation.cadence().raw);
        EXPECT_DOUBLE_EQ(148, device.evaluation.power().raw);
        EXPECT_DOUBLE_EQ(12, device.evaluation.resistance().raw);
    }
}

TEST_F(MobeatzEvaluationTest, CorrectsTheCalculatedPowerWhenTheTrainerSendsNone) {
    settings.qsettings.setValue(QZSettings::watt_gain, 1.5);
    const double calculated = treadmill::wattsCalc(weight, 8, 0);
    horizontreadmill device(false, false);
    treadmillDriver(device);
    device.evaluation.setMode(Evaluation::PowerHalved);
    seconds(device, crossTrainerData(110, -1), 2);
    EXPECT_DOUBLE_EQ(calculated / 2 * 1.5, device.wattsMetric().value());
    EXPECT_EQ(Evaluation::Calculated, device.evaluation.power().source);
    EXPECT_TRUE(qIsNaN(device.evaluation.power().raw));
    device.evaluation.setMode(Evaluation::RawValues);
    seconds(device, crossTrainerData(110, -1), 2);
    EXPECT_DOUBLE_EQ(calculated, device.wattsMetric().value());
}

TEST_F(MobeatzEvaluationTest, HalvesTheCadenceTheTreadmillDriverCalculatesButNotTheSteps) {
    double steps[2], cadence[2];
    for (int halved = 0; halved < 2; halved++) {
        horizontreadmill device(false, false);
        treadmillDriver(device);
        device.evaluation.setMode(halved ? Evaluation::CadenceHalved : Evaluation::Automatic);
        seconds(device, crossTrainerData(-1, 148), 30);
        steps[halved] = device.currentStepCount().value();
        cadence[halved] = device.currentCadence().value();
    }
    EXPECT_GT(cadence[0], 0);
    EXPECT_DOUBLE_EQ(cadence[0] / 2, cadence[1]);
    EXPECT_GT(steps[0], 0);
    EXPECT_DOUBLE_EQ(steps[0], steps[1]);
}

TEST_F(MobeatzEvaluationTest, LeavesTheValuesOfSensorsAlone) {
    settings.qsettings.setValue(QZSettings::power_sensor_name, QStringLiteral("Stryd"));
    settings.qsettings.setValue(QZSettings::cadence_sensor_name, QStringLiteral("Pod"));
    horizontreadmill device(false, false);
    treadmillDriver(device);
    device.evaluation.setMode(Evaluation::BothHalved);
    for (int i = 0; i < 3; i++) {
        device.powerSensor(180);
        device.cadenceSensor(60);
        second(device, crossTrainerData(110, 148));
    }
    EXPECT_DOUBLE_EQ(180, device.wattsMetric().value());
    EXPECT_DOUBLE_EQ(60, device.currentCadence().value());
    EXPECT_EQ(Evaluation::Sensor, device.evaluation.power().source);
    EXPECT_EQ(Evaluation::Sensor, device.evaluation.cadence().source);
}

// ---- Remembering and noting

TEST_F(MobeatzEvaluationTest, RemembersTheModeForEveryTrainer) {
    const QString other = QStringLiteral("AA:BB:CC:44:55:66");
    {
        ypooelliptical device;
        matrix(device);
        device.evaluation.setMode(Evaluation::PowerHalved);
    }
    {
        ypooelliptical device;
        matrix(device, other);
        EXPECT_EQ(Evaluation::Automatic, device.evaluation.mode());
        device.evaluation.setMode(Evaluation::RawValues);
    }
    ypooelliptical first;
    matrix(first);
    EXPECT_EQ(Evaluation::PowerHalved, first.evaluation.mode());
    first.evaluation.setMode(Evaluation::Automatic);
    ypooelliptical again, second;
    matrix(again);
    matrix(second, other);
    EXPECT_EQ(Evaluation::Automatic, again.evaluation.mode());
    EXPECT_EQ(Evaluation::RawValues, second.evaluation.mode());
    // The gains are off from the first packet on
    settings.qsettings.setValue(QZSettings::watt_gain, 0.5);
    feed(second, crossTrainerData(110, 148));
    EXPECT_DOUBLE_EQ(148, second.wattsMetric().value());
}

// What corrects the values of one driver makes those of another one wrong
TEST_F(MobeatzEvaluationTest, RemembersTheModeForEveryDriverOfATrainer) {
    {
        horizontreadmill device(false, false);
        treadmillDriver(device);
        device.evaluation.setMode(Evaluation::CadenceHalved);
        seconds(device, crossTrainerData(110, 148), 2);
        EXPECT_DOUBLE_EQ(55, device.currentCadence().value());
    }
    {
        ypooelliptical device;
        device.setProperty(TrainerDriver::chosenProperty, true);
        matrix(device);
        EXPECT_EQ(Evaluation::Automatic, device.evaluation.mode());
        seconds(device, crossTrainerData(110, 148), 2);
        EXPECT_DOUBLE_EQ(55, device.currentCadence().value());
        device.evaluation.setMode(Evaluation::PowerHalved);
    }
    ypooelliptical byName; // decodes some trainers in another way than the chosen driver
    matrix(byName);
    EXPECT_EQ(Evaluation::Automatic, byName.evaluation.mode());
    horizontreadmill back(false, false);
    treadmillDriver(back);
    EXPECT_EQ(Evaluation::CadenceHalved, back.evaluation.mode());
}

TEST_F(MobeatzEvaluationTest, KnowsWhenTheTreadmillDriverGetsCrossTrainerData) {
    horizontreadmill device(false, false);
    treadmillDriver(device);
    HorizonTreadmillHeartRateTestAccess::feedTreadmillData(device, QByteArray::fromHex("00 00 20 03"));
    EXPECT_FALSE(device.evaluation.hasCrossTrainerData());
    feed(device, crossTrainerData(110, 148));
    EXPECT_TRUE(device.evaluation.hasCrossTrainerData());
}

TEST_F(MobeatzEvaluationTest, RemembersNothingWithoutAnAddress) {
    const QStringList before = settings.qsettings.allKeys();
    fakeelliptical simulator(false, false, true);
    simulator.evaluation.setMode(Evaluation::PowerHalved);
    simulator.advance(100);
    EXPECT_DOUBLE_EQ(simulator.evaluation.power().raw / 2, simulator.wattsMetric().value());
    settings.qsettings.sync();
    EXPECT_EQ(before, settings.qsettings.allKeys());
}

TEST_F(MobeatzEvaluationTest, KnowsTheModesOfTheTraining) {
    const auto changes = [](const bluetoothdevice &device) {
        QStringList list;
        for (const Evaluation::Change &change : device.evaluation.changes())
            list << QString::number(change.second) + ' ' + Evaluation::id(change.mode);
        return list.join(QStringLiteral(", ")).toStdString();
    };
    fakeelliptical device(false, false, true);
    EXPECT_EQ("0 automatik", changes(device));
    device.evaluation.setMode(Evaluation::CadenceHalved);
    EXPECT_EQ("0 upm-halbiert", changes(device));
    device.advance(20);
    device.evaluation.setMode(Evaluation::RawValues);
    device.evaluation.setMode(Evaluation::CadenceHalved); // only tried
    EXPECT_EQ("0 upm-halbiert", changes(device));
    device.advance(40);
    device.evaluation.setMode(Evaluation::BothHalved);
    EXPECT_EQ("0 upm-halbiert, 60 beides-halbiert", changes(device));
    device.clearStats();
    EXPECT_EQ("0 beides-halbiert", changes(device));
}
