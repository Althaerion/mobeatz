#include "Tools/testsettings.h"
#include "bikeaccess.h"
#include "driverdatetime.h"
#include "icgpackets.h"
#include "measurements.h"
#include "qzsettings.h"
#include "rawrecorder.h"
#include "rawreplay.h"

#include <QBluetoothAddress>
#include <QDir>
#include <QLowEnergyController>
#include <QLowEnergyServiceData>
#include <QTemporaryDir>
#include <gtest/gtest.h>

// The two drivers that QZ takes for ICG bikes: flywheelbike for "IC7-BIKE-..." and, by a setting, for "BIKE 1", else
// npecablebike for "BIKE 1". And the two that TrainerDriver takes for "Cycling" when QZ does not know the name: ftmsbike
// and npecablebike

namespace {

using Access = MobeatzBikeAccess;

struct FtmsBike : ftmsbike {
    FtmsBike(bool noWriteResistance, bool noHeartService) : ftmsbike(noWriteResistance, noHeartService, 4, 1) {}
};

/** The own service of an ICG bike, as far as a driver sees it. */
struct IcgService {
    QScopedPointer<QLowEnergyController> controller{QLowEnergyController::createPeripheral()};
    QScopedPointer<QLowEnergyService> service;
    IcgService() {
        QLowEnergyCharacteristicData characteristic;
        characteristic.setUuid(IcgPackets::toTheBike);
        characteristic.setProperties(QLowEnergyCharacteristic::Write);
        QLowEnergyServiceData data;
        data.setType(QLowEnergyServiceData::ServiceTypePrimary);
        data.setUuid(QBluetoothUuid(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e")));
        data.addCharacteristic(characteristic);
        service.reset(controller->addService(data));
    }
};

class MobeatzBikeRecordingTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzBikeRecording")};
    QTemporaryDir folder;
    qint64 now = 1750000000000;
    int turns = 65500; // of the crank
    static constexpr char unknownName[] = "SPIN 7000";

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

    void send(flywheelbike &bike, const IcgPackets::Second &second) {
        for (const QByteArray &packet : IcgPackets::packets(IcgPackets::liveMessage(second)))
            Access::feed(bike, IcgPackets::ownService, packet);
    }
    void send(npecablebike &bike, const IcgPackets::Second &second) { sendWithoutFtms(bike, second); }
    template <class Bike> void sendWithoutFtms(Bike &bike, const IcgPackets::Second &second) {
        for (const QByteArray &packet : IcgPackets::packets(IcgPackets::liveMessage(second)))
            Access::feed(bike, IcgPackets::ownService, packet);
        turns += 1 + second.cadence / 100;
        Access::feed(bike, IcgPackets::cadenceMeasurement, IcgPackets::cadencePacket(turns, int(now % 64000 * 1024 / 1000)));
        Access::feed(bike, IcgPackets::powerMeasurement, IcgPackets::powerPacket(second.watt));
        Access::feed(bike, IcgPackets::heartMeasurement, IcgPackets::heartPacket(second.heart));
    }

    // Not every bike with FTMS has the other services, but what the driver ignores must be recorded too
    void send(FtmsBike &bike, const IcgPackets::Second &second) {
        sendWithoutFtms(bike, second);
        Access::feed(bike, IcgPackets::indoorBikeData, IcgPackets::fitnessMachinePacket(second));
    }

    // Uneven times as over the air, and now and then the feet stand still
    template <class Bike> void ride(Bike &bike, int seconds, int watt) {
        const qint64 end = now + seconds * 1000;
        for (int i = 0; now < end; ++i) {
            DriverDateTime::setReplayTime(now += 190 + i * 7 % 31);
            Access::tick(bike);
            if (i % 4 != 3)
                continue;
            DriverDateTime::setReplayTime(now += 3 + i % 11);
            IcgPackets::Second second{31 + i / 40 % 5, 85 + i % 17, watt + i % 23, 120 + i % 19};
            if (i % 60 > 50)
                second.cadence = second.watt = 0;
            send(bike, second);
        }
    }

    static void connectAs(bluetoothdevice &bike, const QString &name) {
        bike.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("11:22:33:AB:CD:EF")), name, 0);
    }
    static void connect(flywheelbike &bike) { connectAs(bike, QStringLiteral("IC7-BIKE-1")); }
    static void connect(FtmsBike &bike) { connectAs(bike, unknownName); }
    static void connect(npecablebike &bike) {
        connectAs(bike, QStringLiteral("BIKE 1"));
        Access::setBike(bike);
    }

    RawRecording recorded(int index = 0) {
        RawRecorder::waitForWrites();
        const QStringList files = QDir(folder.path()).entryList(QDir::Files, QDir::Name);
        return RawRecording::read(folder.filePath(files.value(index)));
    }

    /** All that went to the bike, over its own service. */
    QStringList commands() {
        QStringList commands;
        for (const RawEvent &event : recorded().events) {
            if (event.type != RawEvent::Command)
                continue;
            EXPECT_EQ(IcgPackets::toTheBike, event.characteristic);
            commands.append(event.data.toHex(' '));
        }
        return commands;
    }
    void clearRecordings() {
        RawRecorder::waitForWrites();
        for (const QString &file : QDir(folder.path()).entryList(QDir::Files))
            QFile::remove(folder.filePath(file));
    }
    template <class Bike> void expectOneMessageWithTheUserData();

    template <class Bike> void expectTheSameInAReplay() {
        QMap<QString, double> training;
        {
            Bike bike(false, false);
            connect(bike);
            ride(bike, 60, 140);
            bike.setPaused(true);
            ride(bike, 30, 90);
            bike.setPaused(false);
            ride(bike, 61, 160);
            training = measurements(&bike);
        }
        EXPECT_GT(training["watt average"], 100);
        EXPECT_GT(training["cadence maximum"], 50);
        EXPECT_GT(training["resistance"], 30);
        EXPECT_LT(training["resistance"], 36);
        EXPECT_GT(training["distance"], 0.2);
        EXPECT_NEAR(121, training["elapsed"], 2);

        const QStringList keys = settings.qsettings.allKeys();
        RawReplay replay(recorded());
        ASSERT_TRUE(replay.device());
        EXPECT_TRUE(replay.device()->connected());
        replay.runToEnd();
        expectSame(training, replay.device());
        EXPECT_EQ(keys, settings.qsettings.allKeys());
    }
};

TEST_F(MobeatzBikeRecordingTest, ReplaysABikeWithOnlyTheIcgService) { expectTheSameInAReplay<flywheelbike>(); }

TEST_F(MobeatzBikeRecordingTest, ReplaysABikeWithCadenceAndPowerService) { expectTheSameInAReplay<npecablebike>(); }

TEST_F(MobeatzBikeRecordingTest, ReplaysABikeWithFtms) { expectTheSameInAReplay<FtmsBike>(); }

// Why such a bike needs npecablebike. The recording is all that is left when it gets ftmsbike anyway
TEST_F(MobeatzBikeRecordingTest, FtmsDriverShowsOnlyThePowerOfABikeWithoutFtmsButRecordsAll) {
    {
        FtmsBike bike(false, false);
        connect(bike);
        for (int i = 0; i < 20; i++) {
            DriverDateTime::setReplayTime(now += 1000);
            sendWithoutFtms(bike, {});
            Access::tick(bike);
        }
        EXPECT_EQ(0, bike.currentCadence().value());
        EXPECT_EQ(160, bike.wattsMetric().value());
        EXPECT_EQ(0, bike.calories().value());
        EXPECT_EQ(0, bike.odometer());
        EXPECT_EQ(0, bike.currentResistance().value());
    }
    QMap<QBluetoothUuid, int> packets;
    int ticks = 0;
    for (const RawEvent &event : recorded().events) {
        if (event.type == RawEvent::Packet)
            packets[event.characteristic]++;
        ticks += event.type == RawEvent::Tick;
    }
    EXPECT_EQ(20, ticks);
    EXPECT_EQ(40, packets[IcgPackets::ownService]);
    for (const QBluetoothUuid &characteristic :
         {IcgPackets::cadenceMeasurement, IcgPackets::powerMeasurement, IcgPackets::heartMeasurement})
        EXPECT_EQ(20, packets[characteristic]) << qPrintable(characteristic.toString());
}

TEST_F(MobeatzBikeRecordingTest, ABikeWithAnUnknownNameHasItsLevelToo) {
    {
        npecablebike bike(false, false);
        connectAs(bike, unknownName);
        ride(bike, 20, 140);
    }
    RawReplay replay(recorded());
    replay.runToEnd();
    EXPECT_GE(replay.device()->currentResistance().value(), 31);
    EXPECT_GT(replay.device()->currentCadence().value(), 50);
    EXPECT_GT(replay.device()->wattsMetric().value(), 100);
}

TEST_F(MobeatzBikeRecordingTest, DecodesWithTheRecordedSettingsOnRequest) {
    settings.qsettings.setValue(QZSettings::cadence_sensor_speed_ratio, 0.5);
    settings.qsettings.setValue(QZSettings::flywheel_filter, 0);
    settings.qsettings.setValue(QZSettings::watt_gain, 1.1);
    settings.qsettings.sync();
    QMap<QString, double> cable, flywheel;
    {
        npecablebike bike(false, false);
        connect(bike);
        ride(bike, 20, 140);
        cable = measurements(&bike);
    }
    now += 60000;
    {
        flywheelbike bike(false, false);
        connect(bike);
        ride(bike, 11, 140); // ends with standing feet
        send(bike, {31, 0, 0, 120});
        Access::tick(bike);
        flywheel = measurements(&bike);
    }
    settings.qsettings.clear();
    settings.qsettings.sync();
    for (int i = 0; i < 2; i++) {
        RawReplay replay(recorded(i), RawReplay::RecordedSettings);
        replay.runToEnd();
        expectSame(i == 0 ? cable : flywheel, replay.device());
    }
}

// The driver ignores two values of 0. What the bike before sent must not count
TEST_F(MobeatzBikeRecordingTest, StartsWithoutARestOfTheBikeBefore) {
    {
        flywheelbike before(false, false);
        send(before, {31, 0, 0, 120});
    }
    DriverDateTime::setReplayTime(now += 60000); // the files are named by the second
    QMap<QString, double> training;
    {
        flywheelbike bike(false, false);
        connect(bike);
        ride(bike, 10, 140);
        send(bike, {31, 0, 0, 120});
        send(bike, {31, 0, 0, 120});
        training = measurements(&bike);
    }
    EXPECT_GT(training["cadence"], 80);
    RawReplay replay(recorded(1));
    replay.runToEnd();
    expectSame(training, replay.device());
}

TEST_F(MobeatzBikeRecordingTest, RecordsEveryTrainingInAFileOfItsOwn) {
    flywheelbike bike(false, false);
    connect(bike);
    ride(bike, 60, 140);
    bike.setPaused(true);
    ride(bike, 40, 0);
    bike.clearStats();
    bike.setPaused(false);
    ride(bike, 60, 180);
    bike.setPaused(true); // writes the rest
    QMap<QString, double> second = measurements(&bike);
    // bike::clearStats() leaves these alone, they still hold the first training
    second.remove("METS average");
    second.remove("METS maximum");

    ASSERT_TRUE(recorded(1).isValid());
    EXPECT_LT(recorded(1).events.constLast().ms, 95000);
    RawReplay replay(recorded(1));
    replay.runToEnd();
    expectSame(second, replay.device());
}

TEST_F(MobeatzBikeRecordingTest, KeepsTheCommandsToTheBike) {
    IcgService service;
    ASSERT_TRUE(service.service);
    {
        flywheelbike bike(false, false);
        connect(bike);
        Access::start(bike, service.service.data());
        send(bike, {});
    }
    EXPECT_EQ(QStringList({"f5 20 20 40 f6"}), commands());
}

// QZ sends an IC5 the user data of somebody else, with age, weight and FTP
TEST_F(MobeatzBikeRecordingTest, NoBikeGetsTheUserDataOfAStrangerWhenItConnects) {
    settings.qsettings.setValue(QZSettings::life_fitness_ic5, true);
    settings.qsettings.sync();
    IcgService service;
    {
        flywheelbike bike(false, false);
        connect(bike);
        Access::start(bike, service.service.data());
        send(bike, {});
    }
    // Only the name of the phone, "Unknown Device"
    EXPECT_EQ(QStringList({"ff 10 05 55 6e 6b 6e 6f 77 6e 20 44 65 76 69 63 65 45 55"}), commands());
}

template <class Bike> void MobeatzBikeRecordingTest::expectOneMessageWithTheUserData() {
    IcgService service;
    {
        Bike bike(false, false);
        connect(bike);
        IcgBike &icg = bike;
        const IcgBike::UserData person{42, 91, 226, 184};
        Access::setService(bike, service.service.data());
        EXPECT_FALSE(icg.takesUserData()) << "other devices have such a service too";
        EXPECT_FALSE(icg.send(person));
        send(bike, {31, 90, 160, 120, 80});
        ASSERT_TRUE(icg.takesUserData());
        EXPECT_EQ(160, icg.live().power);
        EXPECT_EQ(80, icg.live().ftpPercent);
        EXPECT_TRUE(icg.send(person));
        send(bike, {});
        Access::setService(bike, nullptr);
        EXPECT_FALSE(icg.takesUserData());
        EXPECT_FALSE(icg.send(person));
    }
    EXPECT_EQ(QStringList({QString(IcgPackets::knownUserData().toHex(' '))}), commands());
}

TEST_F(MobeatzBikeRecordingTest, EveryDriverOfAnIcgBikeCanSendTheUserData) {
    expectOneMessageWithTheUserData<flywheelbike>();
    clearRecordings();
    expectOneMessageWithTheUserData<npecablebike>();
    clearRecordings();
    expectOneMessageWithTheUserData<FtmsBike>();
}

// The ICG service also has messages with names and data of the person
TEST_F(MobeatzBikeRecordingTest, TestDataHasTheRideButNothingPersonal) {
    const QByteArray phone = IcgPackets::message(5, "Phone of Anna"), user = IcgPackets::message(1, QByteArray(20, 'A'));
    QMap<QString, double> training;
    {
        flywheelbike bike(false, false);
        connect(bike);
        for (const QByteArray &message : {phone, user})
            for (const QByteArray &packet : IcgPackets::packets(message))
                Access::feed(bike, IcgPackets::ownService, packet);
        ride(bike, 20, 140);
        training = measurements(&bike);
    }
    const RawRecording test = recorded().testData();
    QByteArray sent;
    for (const RawEvent &event : test.events) {
        EXPECT_FALSE(event.data.contains("Anna"));
        EXPECT_FALSE(event.data.contains("AAAA"));
        if (event.type == RawEvent::Packet)
            sent += event.data;
    }
    ASSERT_GT(sent.size(), 15 * 34);
    ASSERT_EQ(0, sent.size() % 34);
    for (int from = 0; from < sent.size(); from += 34) {
        const QByteArray message = sent.mid(from, 34);
        EXPECT_EQ(0, message.at(11)); // watts per kg would tell the weight
        char checksum = 0;
        for (const char byte : message.mid(1, 32)) // with the checksum itself
            checksum = char(checksum ^ byte);
        EXPECT_EQ(0, checksum); // else it still tells them
    }
    RawReplay replay(test);
    replay.runToEnd();
    const QMap<QString, double> replayed = measurements(replay.device());
    for (const char *name : {"watt", "cadence", "resistance", "speed", "distance"})
        EXPECT_NEAR(training[name], replayed[name], 1e-9) << name;
}

TEST_F(MobeatzBikeRecordingTest, TestDataHasCadenceAndPower) {
    {
        npecablebike bike(false, false);
        connect(bike);
        ride(bike, 20, 140);
    }
    int cadence = 0, power = 0;
    for (const RawEvent &event : recorded().testData().events) {
        cadence += event.characteristic == IcgPackets::cadenceMeasurement;
        power += event.characteristic == IcgPackets::powerMeasurement;
    }
    EXPECT_GT(cadence, 15);
    EXPECT_EQ(cadence, power);
}

} // namespace
