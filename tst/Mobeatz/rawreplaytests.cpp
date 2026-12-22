#include "Tools/testsettings.h"
#include "driveraccess.h"
#include "driverdatetime.h"
#include "qzsettings.h"
#include "rawrecorder.h"
#include "rawreplay.h"
#include "trainerdriver.h"
#include "treadmillaccess.h"

#include <QBluetoothAddress>
#include <QDir>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <functional>
#include <gtest/gtest.h>

namespace {

void append16(QByteArray &packet, int value) {
    packet.append(char(value & 0xFF));
    packet.append(char(value >> 8));
}

// Cross Trainer Data as an elliptical sends it, all values made up
QByteArray crossTrainerData(double kmh, int stepsPerMinute, int resistance, int watt, int heart) {
    QByteArray packet = QByteArray::fromHex("88 09 00"); // steps, resistance, power, heart rate
    append16(packet, qRound(kmh * 100));
    append16(packet, stepsPerMinute);
    append16(packet, stepsPerMinute);
    append16(packet, resistance);
    append16(packet, watt);
    packet.append(char(heart));
    packet.append(char(0));
    return packet;
}

// What the screen and the training file take from a driver
QMap<QString, double> measurements(bluetoothdevice *device) {
    QMap<QString, double> values;
    const auto add = [&](const char *name, metric value) {
        values[name] = value.value();
        values[QString(name) + " average"] = value.average();
        values[QString(name) + " maximum"] = value.max();
    };
    add("speed", device->currentSpeed());
    add("cadence", device->currentCadence());
    add("resistance", device->currentResistance());
    add("watt", device->wattsMetric());
    add("heart", device->currentHeart());
    add("inclination", device->currentInclination());
    add("METS", device->currentMETS());
    values["distance"] = device->odometer();
    values["calories"] = device->calories().value();
    values["joule"] = device->jouls().value();
    values["elapsed"] = QTime(0, 0).secsTo(device->elapsedTime());
    values["moving"] = QTime(0, 0).secsTo(device->movingTime());
    return values;
}

class MobeatzRawReplayTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzRawReplay")};
    QTemporaryDir folder;
    qint64 now = 1750000000000;
    qint64 sincePacket = 0;

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        DriverDateTime::setReplayTime(now);
        RawRecorder::setFolder(folder.path());
    }
    void TearDown() override {
        RawRecorder::setFolder(QString());
        DriverDateTime::setReplayTime(0);
    }

    static void feed(ypooelliptical &device, const QByteArray &packet) {
        TreadmillHeartRateTestAccess::feed(device, packet);
    }
    static void feed(horizontreadmill &device, const QByteArray &packet) {
        HorizonTreadmillHeartRateTestAccess::feed(device, packet);
    }

    // Uneven times as over the air: the timer of the driver about every 200 ms, packets about every 900 ms
    template <class Device> void ride(Device &device, int seconds, int watt) {
        const qint64 end = now + seconds * 1000;
        for (int i = 0; now < end; ++i) {
            DriverDateTime::setReplayTime(now += 190 + i * 7 % 31);
            QMetaObject::invokeMethod(&device, "update", Qt::DirectConnection);
            if (i % 4 == 3) {
                DriverDateTime::setReplayTime(now += 3 + i % 11);
                feed(device, crossTrainerData(7 + i % 13 / 10.0, 100 + i % 17, 10 + i / 40 % 5, watt + i % 23, 120 + i % 19));
            }
        }
    }

    template <class Device> void connectAs(Device &device, const QString &name) {
        device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("11:22:33:AB:CD:EF")), name, 0);
    }

    RawRecording recorded(int index = 0) {
        RawRecorder::waitForWrites();
        const QStringList files = QDir(folder.path()).entryList(QDir::Files, QDir::Name);
        return RawRecording::read(folder.filePath(files.value(index)));
    }

    static void expectSame(const QMap<QString, double> &expected, bluetoothdevice *device) {
        ASSERT_NE(nullptr, device);
        const QMap<QString, double> actual = measurements(device);
        for (const QString &name : expected.keys())
            EXPECT_NEAR(expected[name], actual[name], 1e-9) << name.toStdString();
    }

    // A training with a pause, recorded. Returns what the driver measured.
    QMap<QString, double> rideOnElliptical(int seconds) {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        ride(device, seconds, 140);
        device.setPaused(true);
        ride(device, seconds / 2, 90);
        device.setPaused(false);
        ride(device, seconds, 160);
        return measurements(&device);
    }
};

// Its name says nothing about the driver
TEST_F(MobeatzRawReplayTest, ReplaysATrainerWithTheChosenDriver) {
    QMap<QString, double> training;
    {
        ypooelliptical device;
        device.setProperty(TrainerDriver::chosenProperty, true);
        connectAs(device, QStringLiteral("HORIZON 1"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        ride(device, 60, 140);
        training = measurements(&device);
    }
    RawReplay replay(recorded(), RawReplay::RecordedSettings);
    replay.runToEnd();
    expectSame(training, replay.device());
}

TEST_F(MobeatzRawReplayTest, MeasuresOnTheEllipticalWhatTheTrainingMeasured) {
    const QMap<QString, double> training = rideOnElliptical(60);
    // the packets did arrive
    EXPECT_GT(training["watt"], 150);
    EXPECT_GT(training["heart"], 100);
    EXPECT_GT(training["distance"], 0.2);
    EXPECT_GT(training["elapsed"], 115);

    RawReplay replay(recorded());
    replay.runToEnd();
    expectSame(training, replay.device());
}

TEST_F(MobeatzRawReplayTest, MeasuresOnAnEllipticalConnectedAsATreadmillWhatTheTrainingMeasured) {
    QMap<QString, double> training;
    {
        horizontreadmill device(false, false);
        connectAs(device, QStringLiteral("Trainer"));
        ride(device, 60, 140);
        device.setPaused(true);
        ride(device, 30, 90);
        device.setPaused(false);
        ride(device, 60, 160);
        training = measurements(&device);
    }
    EXPECT_GT(training["watt"], 0);
    EXPECT_GT(training["distance"], 0.2);

    RawReplay replay(recorded());
    replay.runToEnd();
    expectSame(training, replay.device());
}

TEST_F(MobeatzRawReplayTest, MeasuresTheSameInRealTimeAndFaster) {
    const QMap<QString, double> training = rideOnElliptical(1);
    const RawRecording recording = recorded();

    const auto play = [&](double speed) {
        RawReplay replay(recording);
        QSignalSpy finished(&replay, &RawReplay::finished);
        QElapsedTimer time;
        time.start();
        replay.start(speed);
        EXPECT_TRUE(finished.wait(10000));
        expectSame(training, replay.device());
        return time.elapsed();
    };
    const qint64 length = recording.events.constLast().ms;
    const qint64 realTime = play(1);
    EXPECT_GE(realTime, length - 50);
    EXPECT_LT(realTime, length + 1000);
    EXPECT_LT(play(20), length / 2);
}

TEST_F(MobeatzRawReplayTest, RecordsEveryTrainingOfAConnectionInAFileOfItsOwn) {
    QMap<QString, double> first, second;
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        ride(device, 60, 140);
        device.setPaused(true); // Stop
        first = measurements(&device);
        ride(device, 90, 50);
        device.clearStats(); // Start
        device.setPaused(false);
        ride(device, 60, 180);
        second = measurements(&device);
    }
    // elliptical::clearStats() leaves the statistics of these two alone, they still hold the first training
    second.remove("cadence average");
    second.remove("cadence maximum");
    second.remove("resistance average");
    second.remove("resistance maximum");
    second.remove("METS average");
    second.remove("METS maximum");

    ASSERT_TRUE(recorded(1).isValid());
    RawReplay replay(recorded(1));
    replay.runToEnd();
    expectSame(second, replay.device());
    EXPECT_LT(recorded(1).events.constLast().ms, 100000);

    // The first file goes on until the second training starts, but time and average stand still while paused
    RawReplay firstReplay(recorded(0));
    firstReplay.runToEnd();
    EXPECT_EQ(first["elapsed"], measurements(firstReplay.device())["elapsed"]);
    EXPECT_NEAR(first["watt average"], measurements(firstReplay.device())["watt average"], 1e-9);
}

TEST_F(MobeatzRawReplayTest, DecodesWithTheRecordedGainsOnRequest) {
    settings.qsettings.setValue(QZSettings::watt_gain, 0.5);
    settings.qsettings.setValue(QZSettings::cadence_gain, 2.0);
    const QMap<QString, double> training = rideOnElliptical(10);
    settings.qsettings.clear();

    {
        RawReplay current(recorded());
        current.runToEnd();
        EXPECT_NEAR(training["watt"] * 2, current.device()->wattsMetric().value(), 1e-9);
    }
    RawReplay replay(recorded(), RawReplay::RecordedSettings);
    replay.runToEnd();
    expectSame(training, replay.device());
}

// The modes change while the training runs, the last one is not the one at the start
template <class Device> static void changeModes(Device &device, const std::function<void(int watt)> &ride) {
    device.evaluation.setMode(Evaluation::PowerHalved);
    ride(140);
    device.evaluation.setMode(Evaluation::RawValues);
    ride(160);
    device.evaluation.setMode(Evaluation::BothHalved);
    ride(180);
}

TEST_F(MobeatzRawReplayTest, AppliesTheModesOfTheTraining) {
    settings.qsettings.setValue(QZSettings::watt_gain, 1.2);
    QMap<QString, double> onElliptical, onTreadmill;
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        changeModes(device, [&](int watt) { ride(device, 20, watt); });
        onElliptical = measurements(&device);
    }
    now += 60000;
    {
        horizontreadmill device(false, false);
        connectAs(device, QStringLiteral("Trainer"));
        changeModes(device, [&](int watt) { ride(device, 20, watt); });
        onTreadmill = measurements(&device);
    }
    EXPECT_LT(onElliptical["watt"], 130);
    EXPECT_LT(onTreadmill["watt"], 130);
    const QStringList keys = settings.qsettings.allKeys();
    for (int i = 0; i < 2; i++) {
        RawReplay replay(recorded(i));
        replay.runToEnd();
        expectSame(i == 0 ? onElliptical : onTreadmill, replay.device());
        EXPECT_EQ(Evaluation::BothHalved, replay.device()->evaluation.mode());
    }
    EXPECT_EQ(keys, settings.qsettings.allKeys());
}

// The recording of a second training begins some seconds before it, maybe in another mode
TEST_F(MobeatzRawReplayTest, StartsTheSecondTrainingInTheModeOfItsFirstSecond) {
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        device.evaluation.setMode(Evaluation::PowerHalved);
        ride(device, 60, 140);
        device.evaluation.setMode(Evaluation::RawValues);
        ride(device, 10, 140);
        device.clearStats();
        ride(device, 10, 140);
    }
    const RawRecording second = recorded(1);
    EXPECT_EQ(QStringLiteral("watt-halbiert"), second.header["mode"].toString());
    EXPECT_EQ(QStringLiteral("watt-halbiert"), recorded(0).header["mode"].toString());
    RawReplay replay(second);
    replay.runToEnd();
    EXPECT_EQ(Evaluation::RawValues, replay.device()->evaluation.mode());
}

TEST_F(MobeatzRawReplayTest, CountsAsConnectedAndRecordsNothing) {
    rideOnElliptical(1);
    RawReplay replay(recorded());
    EXPECT_TRUE(replay.device()->connected());
    replay.runToEnd();
    RawRecorder::waitForWrites();
    EXPECT_EQ(1, QDir(folder.path()).entryList(QDir::Files).size());
}

TEST_F(MobeatzRawReplayTest, HasNoDriverForAnUnreadableRecording) {
    RawReplay replay(RawRecording::read(folder.filePath(QStringLiteral("missing"))));
    replay.runToEnd();
    EXPECT_EQ(nullptr, replay.device());
}

} // namespace
