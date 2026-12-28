#include "Tools/testsettings.h"
#include "bikeaccess.h"
#include "devicereport.h"
#include "driveraccess.h"
#include "driverdatetime.h"
#include "rawrecorder.h"
#include "rawrecording.h"
#include "rawreplay.h"
#include "trainerservices.h"
#include "treadmillaccess.h"

#include <QBluetoothAddress>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <gtest/gtest.h>

namespace {

const QString vendorService = TrainerServices::vendorUuid, vendorCommands = TrainerServices::vendorCommandsUuid;

// "1826 read: 2ace notify = , 2902 = 0000 | ..." of a report
QString summary(const QByteArray &json) {
    QStringList services;
    for (const QJsonValue service : QJsonDocument::fromJson(json).object()[QStringLiteral("services")].toArray()) {
        QStringList characteristics;
        for (const QJsonValue characteristic : service[QStringLiteral("characteristics")].toArray()) {
            QStringList properties;
            for (const QJsonValue property : characteristic[QStringLiteral("properties")].toArray())
                properties << property.toString();
            characteristics << QStringLiteral("%1 %2 = %3")
                                   .arg(characteristic[QStringLiteral("uuid")].toString(), properties.join(QLatin1Char('+')),
                                        characteristic[QStringLiteral("value")].toString());
            for (const QJsonValue descriptor : characteristic[QStringLiteral("descriptors")].toArray())
                characteristics << QStringLiteral("%1 = %2").arg(descriptor[QStringLiteral("uuid")].toString(),
                                                                 descriptor[QStringLiteral("value")].toString());
        }
        services << service[QStringLiteral("uuid")].toString() + QLatin1Char(' ') + service[QStringLiteral("state")].toString() +
                        (characteristics.isEmpty() ? QString() : QStringLiteral(": ") + characteristics.join(QStringLiteral(", ")));
    }
    return services.join(QStringLiteral(" | "));
}

const QString completeReport = QStringLiteral("%1 read: %2 writeWithoutResponse+write =  | "
                                              "180a read: 2a25 read = 534e2d34373131 | "
                                              "1826 read: 2ace notify = , 2902 = 0000")
                                   .arg(vendorService, vendorCommands);

// Speed 8.00 km/h, 110 steps/min, resistance 12, 148 W, 131 bpm
const QByteArray packet = QByteArray::fromHex("88 09 00 20 03 6e 00 6e 00 0c 00 94 00 83 00");

class MobeatzDeviceReportTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzDeviceReport")};
    QTemporaryDir folder;
    qint64 now = 1750000000000;
    TrainerServices trainer;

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
    RawRecording recorded(int index = 0) { return RawRecording::read(folder.filePath(files().value(index))); }
    static QStringList reports(const RawRecording &recording) {
        QStringList found;
        for (const RawEvent &event : recording.events)
            if (event.type == RawEvent::Services)
                found << summary(event.data);
        return found;
    }

    template <class Access, class Driver> void expectReportOf(Driver &driver) {
        connectAs(driver, QStringLiteral("Trainer"));
        Access::servicesFound(driver, trainer.all());
        trainer.readAll();
        const RawRecording recording = recorded(files().size() - 1);
        EXPECT_STREQ(driver.metaObject()->className(), qPrintable(recording.header[QStringLiteral("driver")].toString()));
        EXPECT_EQ(QStringList(completeReport), reports(recording)); // without a single packet
    }
};

TEST_F(MobeatzDeviceReportTest, EveryDriverOfTheTrainersLeavesTheServicesInTheRecording) {
    ypooelliptical elliptical;
    expectReportOf<TreadmillHeartRateTestAccess>(elliptical);
    wait(1000);
    horizontreadmill treadmill(false, false);
    expectReportOf<HorizonTreadmillHeartRateTestAccess>(treadmill);
    wait(1000);
    npecablebike icgBike(false, false);
    expectReportOf<MobeatzBikeAccess>(icgBike);
    wait(1000);
    ftmsbike bike(false, false, 4, 1);
    expectReportOf<MobeatzBikeAccess>(bike);
}

TEST_F(MobeatzDeviceReportTest, WaitsForASlowServiceButNotForever) {
    DeviceReport report(50);
    QSignalSpy made(&report, &DeviceReport::made);
    report.watch(TrainerServices::uuids(trainer.all()), trainer.all());
    TrainerServices::read(trainer.fitness);
    TrainerServices::read(trainer.information);
    EXPECT_EQ(0, made.count());

    ASSERT_TRUE(made.wait());
    EXPECT_EQ(vendorService + " unfinished | 180a read: 2a25 read = 534e2d34373131 | 1826 read: 2ace notify = , 2902 = 0000",
              summary(report.json()));
    EXPECT_EQ(3, report.services());
    EXPECT_EQ(1, report.incomplete());

    TrainerServices::read(trainer.vendor); // it came after all
    EXPECT_EQ(2, made.count());
    EXPECT_EQ(completeReport, summary(report.json()));
    EXPECT_EQ(0, report.incomplete());
}

TEST_F(MobeatzDeviceReportTest, NamesTheServicesThatTheDriverLeavesOut) {
    DeviceReport report;
    report.watch(TrainerServices::uuids(trainer.all()), {trainer.fitness});
    TrainerServices::read(trainer.fitness);
    EXPECT_EQ(vendorService + " skipped | 180a skipped | 1826 read: 2ace notify = , 2902 = 0000", summary(report.json()));
    EXPECT_EQ(2, report.incomplete());
}

TEST_F(MobeatzDeviceReportTest, ADriverThatNeverGetsReadyLeavesWhatItHas) {
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("Trainer"));
        TreadmillHeartRateTestAccess::servicesFound(device, trainer.all());
        TrainerServices::read(trainer.information);
        TrainerServices::lose(trainer.fitness);
    }
    EXPECT_EQ(QStringList(vendorService + " unfinished | 180a read: 2a25 read = 534e2d34373131 | 1826 failed"), reports(recorded()));
}

TEST_F(MobeatzDeviceReportTest, StandsInEveryFileOfTheConnection) {
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("Trainer"));
        TreadmillHeartRateTestAccess::servicesFound(device, trainer.all());
        trainer.readAll();
        for (int training = 0; training < 3; training++) {
            device.clearStats();
            for (int second = 0; second < 90; second++) {
                wait(1000);
                TreadmillHeartRateTestAccess::feed(device, packet);
                device.offsetElapsedTime(1);
            }
        }
    }
    ASSERT_EQ(3, files().size());
    for (int file = 0; file < 3; file++) {
        EXPECT_EQ(QStringList(completeReport), reports(recorded(file)));
        EXPECT_EQ(RawEvent::Services, recorded(file).events.constFirst().type);
    }
}

TEST_F(MobeatzDeviceReportTest, StandsInARecordingThatIsSwitchedOnLater) {
    RawRecorder::setFolder(QString());
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("Trainer"));
        TreadmillHeartRateTestAccess::servicesFound(device, trainer.all());
        trainer.readAll();
        EXPECT_EQ(0, files().size());
        wait(60000);
        RawRecorder::setFolder(folder.path());
        TreadmillHeartRateTestAccess::feed(device, packet);
    }
    EXPECT_EQ(QStringList(completeReport), reports(recorded()));
}

TEST_F(MobeatzDeviceReportTest, ABreakTakesNothingFromIt) {
    TrainerServices again, third;
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("Trainer"));
        TreadmillHeartRateTestAccess::servicesFound(device, trainer.all());
        trainer.readAll();
        for (QLowEnergyService *service : trainer.all())
            TrainerServices::lose(service);
        TreadmillHeartRateTestAccess::servicesFound(device, again.all()); // the same again
        again.readAll();
        TreadmillHeartRateTestAccess::servicesFound(device, third.all()); // and gone at once
        TrainerServices::lose(third.vendor);
    }
    EXPECT_EQ(QStringList(completeReport), reports(recorded()));
}

TEST_F(MobeatzDeviceReportTest, IsNotInTheTestDataAndNotInTheLog) {
    static QString log;
    log.clear();
    const auto before = qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &text) { log += text; });
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("Trainer"));
        TreadmillHeartRateTestAccess::servicesFound(device, trainer.all());
        trainer.readAll();
        TreadmillHeartRateTestAccess::feed(device, packet);
    }
    qInstallMessageHandler(before);
    EXPECT_FALSE(log.contains(QStringLiteral("4711")) || log.contains(QStringLiteral("534e2d34"))
                 || log.contains(QStringLiteral("53 4e 2d 34")));

    const RawRecording complete = recorded(), testData = complete.testData();
    EXPECT_EQ(QStringList(completeReport), reports(complete));
    EXPECT_EQ(QStringList(), reports(testData));
    for (const RawEvent &event : testData.events)
        EXPECT_FALSE(event.data.contains("534e2d34373131"));
    EXPECT_EQ(complete.events.size() - 1, testData.events.size());
}

TEST_F(MobeatzDeviceReportTest, AReplayPassesOverIt) {
    {
        ypooelliptical device;
        connectAs(device, QStringLiteral("MX-AS 1"));
        TreadmillHeartRateTestAccess::servicesFound(device, trainer.all());
        trainer.readAll();
        TreadmillHeartRateTestAccess::feed(device, packet);
    }
    RawReplay replay(recorded());
    ASSERT_TRUE(replay.device());
    replay.runToEnd();
    EXPECT_EQ(148, replay.device()->wattsMetric().value());
}

} // namespace
