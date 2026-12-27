#include "Tools/testsettings.h"
#include "driveraccess.h"
#include "matrixpackets.h"
#include "rawreplay.h"
#include "resistancecontrol.h"
#include "treadmillaccess.h"

#include <QDir>
#include <gtest/gtest.h>

namespace {

using Access = TreadmillHeartRateTestAccess;
using Control = ResistanceControl;

// The levels as they stand on the trainer: 1 to 25, also where it counts in tenths
class MobeatzLevelTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzLevel")};

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
    }
    static void call(bluetoothdevice &device, const QString &name) {
        device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(), name, 0);
    }
    static QByteArray reports(int level) {
        MatrixPackets::Second second;
        second.level = level;
        return MatrixPackets::crossTrainerData(second);
    }
};

TEST_F(MobeatzLevelTest, ShowsTheLevelOfTheTrainerWithBothDrivers) {
    for (const auto &driver : {qMakePair(QStringLiteral("ypooelliptical"), true),
                               qMakePair(QStringLiteral("horizontreadmill"), false)}) {
        for (const auto &level : {qMakePair(10, 1), qMakePair(110, 11), qMakePair(250, 25)}) {
            RawReplay replay(MatrixPackets::recording(driver.first, driver.second, {60, level.first}));
            replay.runToEnd();
            ASSERT_NE(nullptr, replay.device());
            metric shown = replay.device()->currentResistance();
            EXPECT_DOUBLE_EQ(level.second, shown.value()) << driver.first.toStdString();
            EXPECT_LE(shown.max(), 25) << driver.first.toStdString();
            EXPECT_GE(shown.min(), 1) << driver.first.toStdString();
            EXPECT_DOUBLE_EQ(level.first, replay.device()->evaluation.resistance().raw) << "as it was sent";
        }
    }
}

// Nobody has seen that they count in tenths
TEST_F(MobeatzLevelTest, LeavesTheLevelsOfOtherTrainersAlone) {
    // The last one is too short for the serial number of a Matrix
    for (const char *name : {"MX-AS 1", "HORIZON 1", "KETTLER 1", "CTM 1"}) {
        ypooelliptical matrix;
        call(matrix, name);
        Access::selectMatrix(matrix);
        Access::feed(matrix, reports(110));
        EXPECT_DOUBLE_EQ(110, matrix.currentResistance().value()) << name;

        ypooelliptical ftms;
        call(ftms, name);
        Access::selectKettler(ftms);
        Access::feed(ftms, reports(110));
        EXPECT_DOUBLE_EQ(110, ftms.currentResistance().value()) << name;

        horizontreadmill treadmill(false, false);
        call(treadmill, name);
        HorizonTreadmillHeartRateTestAccess::feed(treadmill, reports(110));
        EXPECT_DOUBLE_EQ(110, treadmill.currentResistance().value()) << name;
    }
}

// Its hand sensors, for whoever trains without a belt. The pulse comes after both powers and the energy
TEST_F(MobeatzLevelTest, ShowsThePulseThatTheTrainerMeasures) {
    MatrixPackets::Second second;
    second.heart = 141;
    const QByteArray packet = MatrixPackets::crossTrainerData(second);
    ypooelliptical matrix;
    call(matrix, MatrixPackets::name);
    Access::selectMatrix(matrix);
    Access::feed(matrix, packet);
    EXPECT_DOUBLE_EQ(141, matrix.currentHeart().value());

    horizontreadmill treadmill(false, false);
    call(treadmill, MatrixPackets::name);
    HorizonTreadmillHeartRateTestAccess::feed(treadmill, packet);
    EXPECT_DOUBLE_EQ(141, treadmill.currentHeart().value());

    // Some trainers announce the average power and leave it out
    ypooelliptical without;
    call(without, QStringLiteral("MX-AS 1"));
    Access::selectMatrix(without);
    Access::feed(without, QByteArray(packet).remove(24, 2));
    EXPECT_DOUBLE_EQ(141, without.currentHeart().value());

    // No hand on it: no pulse, and nothing else that looks like one
    for (const int none : {0, 255}) {
        second.heart = none;
        ypooelliptical crossTrainer;
        call(crossTrainer, MatrixPackets::name);
        Access::selectMatrix(crossTrainer);
        Access::feed(crossTrainer, MatrixPackets::crossTrainerData(second));
        EXPECT_DOUBLE_EQ(0, crossTrainer.currentHeart().value()) << none;
        horizontreadmill asTreadmill(false, false);
        call(asTreadmill, MatrixPackets::name);
        HorizonTreadmillHeartRateTestAccess::feed(asTreadmill, MatrixPackets::crossTrainerData(second));
        EXPECT_DOUBLE_EQ(0, asTreadmill.currentHeart().value()) << none;
    }
}

// The app and the trainer, second by second. The trainer reports in tenths what it was told
class MobeatzLevelControlTest : public MobeatzLevelTest {
  protected:
    RecordingElliptical trainer;
    Control control;
    qint64 now = 0;

    void SetUp() override {
        MobeatzLevelTest::SetUp();
        Access::connectWithoutBluetooth(trainer);
        call(trainer, MatrixPackets::name);
        Access::selectMatrix(trainer);
        Access::feedResistanceRange(trainer, QByteArray());
        control.allow(Control::Plan);
        report(60, 2);
    }
    void report(int level, int seconds) {
        for (int i = 0; i < seconds; i++) {
            Access::feed(trainer, reports(level));
            Access::update(trainer);
            control.update(&trainer, now += 1000);
        }
    }
    QStringList sent() {
        QStringList commands;
        for (const QByteArray &bytes : qAsConst(trainer.written))
            commands << QString::fromLatin1(bytes.toHex(' '));
        trainer.written.clear();
        return commands;
    }
};

TEST_F(MobeatzLevelControlTest, TakesTheCommandedLevelForWhatItIs) {
    ASSERT_TRUE(control.request(Control::Plan, 11));
    report(60, 1);
    EXPECT_EQ(QStringList{QStringLiteral("04 6e 00")}, sent());
    report(110, 60);
    EXPECT_EQ(11, control.reported());
    EXPECT_EQ(Control::Following, control.state());

    // It is there already
    ASSERT_TRUE(control.request(Control::Plan, 11));
    report(110, 1);
    EXPECT_EQ(QStringList(), sent());

    report(120, 5);
    EXPECT_EQ(Control::Intervened, control.state());
}

TEST_F(MobeatzLevelControlTest, SendsAtMost25WithoutARange) {
    EXPECT_EQ(25, control.highest());
    ASSERT_TRUE(control.request(Control::Plan, 40));
    report(60, 1);
    trainer.changeResistance(40); // past the control, as QZ does
    report(60, 1);
    EXPECT_EQ((QStringList{QStringLiteral("04 fa 00"), QStringLiteral("04 fa 00")}), sent());

    report(300, 1);
    EXPECT_EQ(30, trainer.currentResistance().value()) << "the trainer knows best where it is";
}

// Some drivers turn the power into a level
TEST_F(MobeatzLevelControlTest, APowerIsNoWayAround25) {
    control.programPower(400);
    report(60, 1);
    EXPECT_EQ(QStringList{QStringLiteral("04 fa 00")}, sent());
    report(250, 60);
    EXPECT_EQ(25, control.level());
    EXPECT_EQ(Control::Following, control.state());
}

// Recordings of a real trainer stay on the computer they were copied to: MOBEATZ_RECORDINGS names their folder
TEST_F(MobeatzLevelTest, ReplaysRealRecordings) {
    const QString folder = qEnvironmentVariable("MOBEATZ_RECORDINGS");
    if (folder.isEmpty())
        GTEST_SKIP() << "no folder with recordings";
    const QFileInfoList files = QDir(folder).entryInfoList({QStringLiteral("*") + RawRecording::fileSuffix});
    EXPECT_FALSE(files.isEmpty());
    for (int i = 0; i < files.size(); i++) {
        const RawRecording recording = RawRecording::read(files.at(i).filePath());
        RawReplay replay(recording);
        replay.runToEnd();
        ASSERT_NE(nullptr, replay.device()) << i;
        metric level = replay.device()->currentResistance();
        const Evaluation::Value sent = replay.device()->evaluation.resistance();
        EXPECT_EQ(Evaluation::Sent, sent.source) << i;
        EXPECT_DOUBLE_EQ(sent.raw, level.value() * 10) << i;
        EXPECT_GE(level.min(), 1) << i;
        EXPECT_LE(level.max(), 25) << i;
        if (recording.header[QStringLiteral("driver")].toString() == QStringLiteral("ypooelliptical"))
            EXPECT_EQ(25, replay.device()->maxResistance()) << i;
        int pulse = 0; // the highest, 0 and 255 are none
        for (const RawEvent &event : recording.events) {
            if (event.characteristic == QBluetoothUuid(quint16(0x2ACE)) && event.data.size() == 37 && uchar(event.data.at(31)) != 255)
                pulse = qMax<int>(pulse, uchar(event.data.at(31)));
        }
        EXPECT_TRUE(replay.device()->currentHeart().max() == pulse) << i; // without the values, they are private
    }
}

} // namespace
