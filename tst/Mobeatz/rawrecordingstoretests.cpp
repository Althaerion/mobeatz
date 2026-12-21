#include "Tools/testsettings.h"
#include "driveraccess.h"
#include "driverdatetime.h"
#include "qzsettings.h"
#include "rawrecorder.h"
#include "rawrecording.h"
#include "rawrecordingstore.h"
#include "rawreplay.h"
#include "screenshot.h"

#include <QBluetoothAddress>
#include <QDir>
#include <QJsonDocument>
#include <QQmlContext>
#include <QTemporaryDir>
#include <gtest/gtest.h>

namespace {

// 8.00 km/h, 110 steps/min, resistance 12, 148 W, 131 bpm, made up
const QByteArray packet = QByteArray::fromHex("88 09 00 20 03 6e 00 6e 00 0c 00 94 00 83 00");

class MobeatzRawRecordingStoreTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzRawRecordings")};
    QTemporaryDir folder;
    qint64 now = QDateTime(QDate(2025, 6, 15), QTime(18, 30)).toMSecsSinceEpoch();

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        DriverDateTime::setReplayTime(now);
    }
    void TearDown() override {
        RawRecorder::setFolder(QString());
        DriverDateTime::setReplayTime(0);
    }

    void record(const QString &trainer, int seconds) {
        ypooelliptical device;
        ride(device, trainer, seconds);
    }
    void ride(ypooelliptical &device, const QString &trainer, int seconds) {
        device.bluetoothDevice =
            QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("11:22:33:AB:CD:EF")), trainer, 0);
        TreadmillHeartRateTestAccess::selectMatrix(device);
        for (int second = 0; second < seconds; ++second) {
            DriverDateTime::setReplayTime(now += 1000);
            TreadmillHeartRateTestAccess::feed(device, packet);
        }
    }
    void nextDay() { DriverDateTime::setReplayTime(now += 24 * 3600 * 1000); }

    QString path(const QVariant &entry) {
        return folder.filePath(entry.toMap()[QStringLiteral("file")].toString());
    }
};

TEST_F(MobeatzRawRecordingStoreTest, ListsTheNewestFirstWithTheSpaceTheyTake) {
    RawRecordingStore recordings(folder.path());
    record(QStringLiteral("MX-AS 1"), 10);
    nextDay();
    record(QStringLiteral("MX-AS 2"), 600);
    RawRecorder::waitForWrites();
    recordings.refresh();

    const QVariantList files = recordings.files();
    ASSERT_EQ(2, files.size());
    EXPECT_EQ("MX-AS 2", files.at(0).toMap()[QStringLiteral("trainer")].toString().toStdString());
    EXPECT_EQ("MX-AS 1", files.at(1).toMap()[QStringLiteral("trainer")].toString().toStdString());
    EXPECT_EQ(QDate(2025, 6, 16), files.at(0).toMap()[QStringLiteral("start")].toDateTime().date());
    const qint64 first = QFileInfo(path(files.at(0))).size(), second = QFileInfo(path(files.at(1))).size();
    EXPECT_GT(first, 0);
    EXPECT_EQ(first, files.at(0).toMap()[QStringLiteral("size")].toLongLong());
    EXPECT_EQ(first + second, recordings.totalSize());
}

TEST_F(MobeatzRawRecordingStoreTest, DeletesOneAndLeavesTheOthers) {
    RawRecordingStore recordings(folder.path());
    record(QStringLiteral("MX-AS 1"), 10);
    nextDay();
    record(QStringLiteral("MX-AS 2"), 10);
    RawRecorder::waitForWrites();
    recordings.refresh();

    EXPECT_TRUE(recordings.remove(recordings.files().at(0).toMap()[QStringLiteral("file")].toString()));
    ASSERT_EQ(1, recordings.files().size());
    EXPECT_EQ("MX-AS 1", recordings.files().at(0).toMap()[QStringLiteral("trainer")].toString().toStdString());
    EXPECT_EQ(1, QDir(folder.path()).entryList(QDir::Files).size());
}

TEST_F(MobeatzRawRecordingStoreTest, KeepsTheRecordingOfTheCurrentTraining) {
    RawRecordingStore recordings(folder.path());
    ypooelliptical device;
    ride(device, QStringLiteral("MX-AS 1"), 10);
    RawRecorder::waitForWrites();
    recordings.refresh();

    ASSERT_EQ(1, recordings.files().size());
    EXPECT_TRUE(recordings.files().at(0).toMap()[QStringLiteral("writing")].toBool());
    EXPECT_FALSE(recordings.remove(recordings.files().at(0).toMap()[QStringLiteral("file")].toString()));
    EXPECT_EQ(1, QDir(folder.path()).entryList(QDir::Files).size());
}

TEST_F(MobeatzRawRecordingStoreTest, DeletesNothingOutsideItsFolder) {
    QDir(folder.path()).mkdir(QStringLiteral("recordings"));
    QFile other(folder.filePath(QStringLiteral("other.mobraw")));
    ASSERT_TRUE(other.open(QIODevice::WriteOnly));
    RawRecordingStore recordings(folder.filePath(QStringLiteral("recordings")));

    EXPECT_FALSE(recordings.remove(QStringLiteral("../other.mobraw")));
    EXPECT_TRUE(other.exists());
}

TEST_F(MobeatzRawRecordingStoreTest, ExportsTestDataWithoutAddressDateAndPerson) {
    settings.qsettings.setValue(QZSettings::weight, 81.5);
    RawRecordingStore recordings(folder.path());
    double speed = 0, distance = 0;
    {
        ypooelliptical device;
        // some trainers have the end of their address in the name
        ride(device, QStringLiteral("MX-AS ABCDEF"), 60);
        // characteristics that are not FTMS can hold a serial number or the name of a user
        device.rawRecorder.packet(QBluetoothUuid((quint16)0x2A25), "SERIAL4711");
        device.rawRecorder.command(QBluetoothUuid((quint16)0xFFF3), "Anna");
        device.rawRecorder.command(QBluetoothUuid((quint16)0x2AD9), QByteArray::fromHex("04 78"));
        speed = device.currentSpeed().value();
        distance = device.odometer();
        EXPECT_GT(distance, 0);
    }
    RawRecorder::waitForWrites();
    recordings.refresh();
    const QString original = path(recordings.files().at(0));
    const QString exported = folder.filePath(QStringLiteral("testdaten.mobraw"));
    ASSERT_TRUE(RawRecordingStore::exportTestData(original, exported));

    // the name of the trainer is complete in the recording itself
    EXPECT_EQ("MX-AS ABCDEF",
              RawRecording::read(original).header[QStringLiteral("trainer")].toString().toStdString());

    const RawRecording testData = RawRecording::read(exported);
    ASSERT_TRUE(testData.isValid());
    const QByteArray header = QJsonDocument(testData.header).toJson();
    EXPECT_FALSE(header.contains("ABCDEF")) << header.toStdString();
    EXPECT_FALSE(header.contains("2025")) << header.toStdString();
    EXPECT_FALSE(header.contains("81.5")) << header.toStdString();
    EXPECT_TRUE(testData.header[QStringLiteral("trainer")].toString().startsWith(QStringLiteral("MX-AS ")));
    int commands = 0;
    for (const RawEvent &event : testData.events) {
        EXPECT_FALSE(event.data.contains("SERIAL"));
        EXPECT_FALSE(event.data.contains("Anna"));
        commands += event.type == RawEvent::Command;
    }
    EXPECT_EQ(1, commands);

    RawReplay replay(testData);
    replay.runToEnd();
    ASSERT_NE(nullptr, replay.device());
    EXPECT_DOUBLE_EQ(speed, replay.device()->currentSpeed().value());
    EXPECT_NEAR(distance, replay.device()->odometer(), 1e-9);
}

TEST_F(MobeatzRawRecordingStoreTest, PageShowsListAndSpace) {
    RawRecordingStore recordings(folder.path());
    const QUrl page(QStringLiteral("qrc:/mobeatz/qml/RawRecordings.qml"));
    {
        Screenshot empty;
        empty.engine.rootContext()->setContextProperty(QStringLiteral("rawRecordings"), &recordings);
        EXPECT_TRUE(empty.save(page, QStringLiteral("rohdaten-leer")));
    }
    for (int minutes : {63, 11, 3}) {
        record(QStringLiteral("MX-AS 1"), minutes * 60);
        nextDay();
    }
    ypooelliptical running;
    ride(running, QStringLiteral("MX-AS 1"), 300);
    RawRecorder::waitForWrites();

    Screenshot full;
    full.engine.rootContext()->setContextProperty(QStringLiteral("rawRecordings"), &recordings);
    EXPECT_TRUE(full.save(page, QStringLiteral("rohdaten")));
    EXPECT_EQ(4, recordings.files().size()); // the page has read the folder
    EXPECT_TRUE(full.save(page, QStringLiteral("rohdaten-loeschen"),
                          {{QStringLiteral("selected"), recordings.files().at(1).toMap()},
                           {QStringLiteral("action"), QStringLiteral("delete")}}));
    EXPECT_TRUE(full.save(page, QStringLiteral("rohdaten-teilen"),
                          {{QStringLiteral("selected"), recordings.files().at(1).toMap()},
                           {QStringLiteral("action"), QStringLiteral("share")}}));
}

} // namespace
