#include "Tools/testsettings.h"
#include "bikeaccess.h"
#include "driveraccess.h"
#include "driverdatetime.h"
#include "qzsettings.h"
#include "rawrecorder.h"
#include "rawrecording.h"
#include "trainerdriver.h"
#include "treadmillaccess.h"

#include <QBluetoothAddress>
#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QLowEnergyController>
#include <QScopedPointer>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <gtest/gtest.h>
#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/resource.h>
#endif

namespace {

const qint64 startTime = 1750000000000;
const QBluetoothUuid crossTrainerData((quint16)0x2ACE);
const QBluetoothUuid controlPoint((quint16)0x2AD9);

// Speed 8.00 km/h, 110 steps/min, resistance 12, 148 W, 131 bpm. Made up, as all data in these tests.
const QByteArray packet = QByteArray::fromHex("88 09 00 20 03 6e 00 6e 00 0c 00 94 00 83 00");

class MobeatzRawRecordingTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzRawRecording")};
    QTemporaryDir folder;
    qint64 now = startTime;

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

    void wait(qint64 ms) { DriverDateTime::setReplayTime(now += ms); }

    static void connectAs(bluetoothdevice &device, const QString &name) {
        device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("11:22:33:AB:CD:EF")), name, 0);
    }

    QStringList files() {
        RawRecorder::waitForWrites();
        return QDir(folder.path()).entryList(QDir::Files, QDir::Name);
    }
    RawRecording read(int index = 0) { return RawRecording::read(folder.filePath(files().value(index))); }

    static QList<RawEvent> events(const RawRecording &recording, RawEvent::Type type) {
        QList<RawEvent> found;
        for (const RawEvent &event : recording.events)
            if (event.type == type)
                found.append(event);
        return found;
    }
};

TEST_F(MobeatzRawRecordingTest, KeepsTimeCharacteristicAndBytesOfEveryPacket) {
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        wait(700);
        TreadmillHeartRateTestAccess::feed(device, packet);
        wait(1003);
        TreadmillHeartRateTestAccess::feed(device, packet.left(9));
    }

    const QList<RawEvent> packets = events(read(), RawEvent::Packet);
    ASSERT_EQ(2, packets.size());
    EXPECT_EQ(700, packets.at(0).ms);
    EXPECT_EQ(crossTrainerData, packets.at(0).characteristic);
    EXPECT_EQ(packet, packets.at(0).data);
    EXPECT_EQ(1703, packets.at(1).ms);
    EXPECT_EQ(packet.left(9), packets.at(1).data);
}

// homeform pauses a driver as soon as it is made, the person presses Start some seconds after the first values
TEST_F(MobeatzRawRecordingTest, StartingTheTrainingAfterConnectingMakesNoSecondRecording) {
    const auto connectAndTrain = [&](auto &device, const auto &feed) {
        wait(80);
        device.setPaused(true);
        for (int second = 0; second < 8; ++second) {
            wait(1000);
            feed();
        }
        device.clearStats();
        device.setPaused(false);
        for (int second = 0; second < 5; ++second) {
            wait(1000);
            feed();
        }
    };
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        connectAndTrain(device, [&] { TreadmillHeartRateTestAccess::feed(device, packet); });
    }
    wait(60000);
    {
        npecablebike device(false, false);
        connectAs(device, QStringLiteral("BIKE 1"));
        connectAndTrain(device, [&] {
            MobeatzBikeAccess::feed(device, QBluetoothUuid((quint16)0x2A63), QByteArray::fromHex("00 00 64 00"));
        });
    }

    QStringList recordings;
    for (int i = 0; i < files().size(); ++i)
        recordings << QStringLiteral("%1 from %2 ms: %3 packets")
                          .arg(read(i).header[QStringLiteral("driver")].toString())
                          .arg(QDateTime::fromString(read(i).header[QStringLiteral("start")].toString(), Qt::ISODateWithMs)
                                   .toMSecsSinceEpoch() - startTime)
                          .arg(events(read(i), RawEvent::Packet).size());
    EXPECT_EQ("ypooelliptical from 0 ms: 13 packets, npecablebike from 73080 ms: 13 packets",
              recordings.join(QStringLiteral(", ")).toStdString());
    EXPECT_EQ(1, events(read(0), RawEvent::TrainingStarted).size());
    EXPECT_EQ(1, events(read(1), RawEvent::TrainingStarted).size());
}

TEST_F(MobeatzRawRecordingTest, LosesOnlyTheLastSecondsInACrash) {
    ypooelliptical device;
    connectAs(device, QStringLiteral("MX-AS 1"));
    TreadmillHeartRateTestAccess::selectMatrix(device);
    for (int second = 1; second <= 60; ++second) {
        wait(1000);
        TreadmillHeartRateTestAccess::feed(device, packet);
    }

    // The driver is still there, as it is when the app is killed: what is in the file now is what remains
    const RawRecording recording = read();
    ASSERT_TRUE(recording.isValid());
    ASSERT_FALSE(recording.events.isEmpty());
    EXPECT_GE(recording.events.constLast().ms, 55000);
}

TEST_F(MobeatzRawRecordingTest, ReadsAFileWhoseLastBlockIsCutOff) {
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        for (int second = 1; second <= 60; ++second) {
            wait(1000);
            TreadmillHeartRateTestAccess::feed(device, packet);
        }
    }
    const int complete = read().events.size();
    QFile file(folder.filePath(files().value(0)));
    ASSERT_TRUE(file.resize(file.size() - 1));

    EXPECT_EQ(60, complete);
    EXPECT_GE(read().events.size(), 54);
    EXPECT_LT(read().events.size(), 60);
}

#ifdef Q_OS_UNIX
// No file of this process can grow beyond the size: like a full storage, in the middle of a block
class FullStorage {
  public:
    explicit FullStorage(qint64 size) {
        m_handler = signal(SIGXFSZ, SIG_IGN);
        getrlimit(RLIMIT_FSIZE, &m_before);
        rlimit limit = m_before;
        limit.rlim_cur = rlim_t(size);
        setrlimit(RLIMIT_FSIZE, &limit);
    }
    ~FullStorage() {
        setrlimit(RLIMIT_FSIZE, &m_before);
        signal(SIGXFSZ, m_handler);
    }

  private:
    rlimit m_before;
    void (*m_handler)(int);
};

TEST_F(MobeatzRawRecordingTest, AFullStorageCostsNothingThatWasMeasured) {
    ypooelliptical device;
    connectAs(device, QStringLiteral("MX-AS 1"));
    TreadmillHeartRateTestAccess::selectMatrix(device);
    const auto train = [&](int seconds) {
        for (int i = 0; i < seconds; i++) {
            wait(1000);
            TreadmillHeartRateTestAccess::feed(device, packet);
        }
        RawRecorder::waitForWrites();
    };
    train(20);
    const int before = events(read(), RawEvent::Packet).size();
    ASSERT_GT(before, 0);
    EXPECT_FALSE(RawRecorder::failing());
    {
        FullStorage full(QFileInfo(folder.filePath(files().value(0))).size() + 20);
        train(20);
        EXPECT_TRUE(RawRecorder::failing());
        EXPECT_TRUE(read().isValid()); // no half block in it
        EXPECT_EQ(before, events(read(), RawEvent::Packet).size());
    }
    train(20);
    EXPECT_FALSE(RawRecorder::failing());
    const QList<RawEvent> packets = events(read(), RawEvent::Packet);
    ASSERT_GE(packets.size(), 54);
    for (int i = 0; i < packets.size(); i++)
        EXPECT_EQ((i + 1) * 1000, packets.at(i).ms);
}

TEST_F(MobeatzRawRecordingTest, AStorageFullFromTheStartOnlyDelaysTheFile) {
    ypooelliptical device;
    connectAs(device, QStringLiteral("MX-AS 1"));
    TreadmillHeartRateTestAccess::selectMatrix(device);
    const auto train = [&](int seconds) {
        for (int i = 0; i < seconds; i++) {
            wait(1000);
            TreadmillHeartRateTestAccess::feed(device, packet);
        }
        RawRecorder::waitForWrites();
    };
    {
        FullStorage full(20);
        train(20);
        EXPECT_TRUE(RawRecorder::failing());
    }
    train(20);
    EXPECT_FALSE(RawRecorder::failing());
    ASSERT_EQ(1, files().size());
    EXPECT_GE(events(read(), RawEvent::Packet).size(), 34);
}
#endif

// A service with an FTMS control point that accepts writes. It belongs to a controller in the peripheral role: one that
// is connected to a trainer needs a trainer.
class ControlPoint {
  public:
    QScopedPointer<QLowEnergyController> controller{QLowEnergyController::createPeripheral()};
    QScopedPointer<QLowEnergyService> service;

    ControlPoint() {
        QLowEnergyCharacteristicData characteristic;
        characteristic.setUuid(controlPoint);
        characteristic.setProperties(QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::Indicate);
        characteristic.setValue(QByteArray(1, 0));
        QLowEnergyServiceData data;
        data.setType(QLowEnergyServiceData::ServiceTypePrimary);
        data.setUuid(QBluetoothUuid((quint16)0x1826));
        data.addCharacteristic(characteristic);
        service.reset(controller->addService(data));
    }
};

TEST_F(MobeatzRawRecordingTest, KeepsCommandsToTheEllipticalAsSent) {
    ControlPoint trainer;
    ASSERT_TRUE(trainer.service);
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        TreadmillHeartRateTestAccess::feed(device, packet);
        TreadmillHeartRateTestAccess::forceResistance(device, 7); // no connection: nothing is sent
        TreadmillHeartRateTestAccess::setControlPoint(device, trainer.service.data());
        wait(2000);
        TreadmillHeartRateTestAccess::forceResistance(device, 12);
    }

    const QList<RawEvent> commands = events(read(), RawEvent::Command);
    ASSERT_EQ(1, commands.size());
    EXPECT_EQ(2000, commands.at(0).ms);
    EXPECT_EQ(controlPoint, commands.at(0).characteristic);
    EXPECT_EQ("04 78", commands.at(0).data.left(2).toHex(' '));
}

TEST_F(MobeatzRawRecordingTest, TheEllipticalKnowsWhetherItsTrainerTakesLevels) {
    ControlPoint trainer;
    ASSERT_TRUE(trainer.service);
    for (const bool withControlPoint : {false, true}) {
        ypooelliptical device;
        connectAs(device, QStringLiteral("Trainer"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        EXPECT_TRUE(device.canSetResistance()) << "not known yet";
        if (withControlPoint)
            TreadmillHeartRateTestAccess::setControlPoint(device, trainer.service.data());
        QSignalSpy ready(&device, &bluetoothdevice::connectedAndDiscovered);
        TreadmillHeartRateTestAccess::servicesDiscovered(device);
        EXPECT_EQ(withControlPoint, device.canSetResistance());
        EXPECT_EQ(1, ready.count()) << "then the app connects the heart rate belt";
    }
}

TEST_F(MobeatzRawRecordingTest, ShowsTheFallbackOfTheResistanceToOneByte) {
    ControlPoint trainer;
    ASSERT_TRUE(trainer.service);
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("Trainer"));
        TreadmillHeartRateTestAccess::selectMatrix(device);
        TreadmillHeartRateTestAccess::setControlPoint(device, trainer.service.data());
        TreadmillHeartRateTestAccess::feed(device, packet);
        TreadmillHeartRateTestAccess::forceResistance(device, 12);
        TreadmillHeartRateTestAccess::answer(device, "80 04 03");
        TreadmillHeartRateTestAccess::forceResistance(device, 12);
    }

    QStringList controlled;
    for (const RawEvent &event : read().testData().events)
        if (event.characteristic == controlPoint)
            controlled << QString::fromLatin1((event.type == RawEvent::Command ? "> " : "< ") + event.data.toHex(' '));
    EXPECT_EQ("> 04 78 00, < 80 04 03, > 04 78", controlled.join(QStringLiteral(", ")).toStdString());
}

TEST_F(MobeatzRawRecordingTest, KeepsPacketsAndCommandsOfAnEllipticalConnectedAsATreadmill) {
    ControlPoint trainer;
    ASSERT_TRUE(trainer.service);
    {
        horizontreadmill device(false, false);
        connectAs(device, QStringLiteral("Trainer"));
        HorizonTreadmillHeartRateTestAccess::feed(device, packet);
        HorizonTreadmillHeartRateTestAccess::setControlPoint(device, trainer.service.data());
        wait(2000);
        device.forceSpeed(8.5);
    }

    const RawRecording recording = read();
    EXPECT_EQ("horizontreadmill", recording.header[QStringLiteral("driver")].toString().toStdString());
    ASSERT_EQ(1, events(recording, RawEvent::Packet).size());
    EXPECT_EQ(packet, events(recording, RawEvent::Packet).at(0).data);
    const QList<RawEvent> commands = events(recording, RawEvent::Command);
    ASSERT_FALSE(commands.isEmpty());
    EXPECT_EQ(controlPoint, commands.at(0).characteristic);
    EXPECT_EQ("02 52 03", commands.constLast().data.toHex(' '));
}

TEST_F(MobeatzRawRecordingTest, NamesTrainerVersionModeAndGainsButNoAddress) {
    settings.qsettings.setValue(QZSettings::watt_gain, 0.5);
    settings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("Belt of Anna"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.2.3"));
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        device.rawRecorder.setMode(QStringLiteral("rohwerte"));
        device.setProperty(TrainerDriver::originProperty, QStringLiteral("automatik (no choice), address ends with 00:01"));
        TreadmillHeartRateTestAccess::feed(device, packet);
        wait(100);
        device.rawRecorder.setMode(QStringLiteral("automatik"));
    }

    const RawRecording recording = read();
    EXPECT_EQ("ypooelliptical", recording.header[QStringLiteral("driver")].toString().toStdString());
    EXPECT_EQ("MX-AS 1", recording.header[QStringLiteral("trainer")].toString().toStdString());
    EXPECT_EQ("automatik (no choice), address ends with 00:01",
              recording.header[QStringLiteral("driverOrigin")].toString().toStdString());
    EXPECT_FALSE(recording.testData().header.contains(QStringLiteral("driverOrigin")));
    EXPECT_EQ("1.2.3", recording.header[QStringLiteral("app")].toString().toStdString());
    EXPECT_EQ("rohwerte", recording.header[QStringLiteral("mode")].toString().toStdString());
    EXPECT_EQ(startTime, QDateTime::fromString(recording.header[QStringLiteral("start")].toString(), Qt::ISODateWithMs)
                             .toMSecsSinceEpoch());
    const QJsonObject used = recording.header[QStringLiteral("settings")].toObject();
    EXPECT_EQ(0.5, used[QZSettings::watt_gain].toDouble());
    EXPECT_EQ(1.0, used[QZSettings::cadence_gain].toDouble());

    const QList<RawEvent> modes = events(recording, RawEvent::Mode);
    ASSERT_EQ(1, modes.size());
    EXPECT_EQ(100, modes.at(0).ms);
    EXPECT_EQ("automatik", modes.at(0).data);

    const QByteArray everything = QJsonDocument(recording.header).toJson().toUpper();
    EXPECT_FALSE(everything.contains("AB:CD:EF"));
    EXPECT_FALSE(everything.contains("ANNA"));
}

TEST_F(MobeatzRawRecordingTest, NotesWhatTheControlByThePulseDid) {
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::feed(device, packet);
        wait(700);
        device.rawRecorder.pulseControl("312 raised 8 118 130 10");
    }
    const QList<RawEvent> noted = events(read(), RawEvent::PulseControl);
    ASSERT_EQ(1, noted.size());
    EXPECT_EQ(700, noted.at(0).ms);
    EXPECT_EQ("312 raised 8 118 130 10", noted.at(0).data);
}

TEST_F(MobeatzRawRecordingTest, NotesASettingChangedDuringTheTraining) {
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::feed(device, packet);
        wait(6000);
        TreadmillHeartRateTestAccess::feed(device, packet);
        settings.qsettings.setValue(QZSettings::watt_gain, 0.5);
        wait(6000);
        TreadmillHeartRateTestAccess::feed(device, packet);
    }

    const RawRecording recording = read();
    EXPECT_EQ(1.0, recording.header[QStringLiteral("settings")].toObject()[QZSettings::watt_gain].toDouble());
    const QList<RawEvent> changes = events(recording, RawEvent::Settings);
    ASSERT_EQ(1, changes.size());
    EXPECT_EQ(0.5, QJsonDocument::fromJson(changes.at(0).data).object()[QZSettings::watt_gain].toDouble());
}

} // namespace
