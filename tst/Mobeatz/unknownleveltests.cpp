#include "Tools/testsettings.h"
#include "driveraccess.h"
#include "heartzones.h"
#include "livestate.h"
#include "mobeatz/driverdatetime.h"
#include "replay.h"
#include "resistancecontrol.h"

#include <cmath>
#include <gtest/gtest.h>

// A trainer that sends no level: nothing may take an estimated one for it

namespace {

using Access = TreadmillHeartRateTestAccess;

class MobeatzUnknownLevelTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzUnknownLevel")};
    RecordingElliptical trainer;
    ResistanceControl resistance;
    LiveState live;
    qint64 now = 1800000000000;

    MobeatzUnknownLevelTest() {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
        settings.qsettings.setValue(HeartZones::maximumKey, 180);
        settings.qsettings.sync();
        settings.activate();
        trainer.evaluation.enable();
        live.powerControl()->connectTo(&resistance);
        live.pulseControl()->connectTo(&resistance, live.powerControl());
    }
    ~MobeatzUnknownLevelTest() override { DriverDateTime::setReplayTime(0); }
    // 8 km/h, 120 steps, 150 W, 120 bpm, in one of them level 12
    const QByteArray without = QByteArray::fromHex("080900" "2003" "7800" "7800" "9600" "78" "0000");
    const QByteArray with = QByteArray::fromHex("880900" "2003" "7800" "7800" "0c00" "9600" "78" "0000");

    void train(const QByteArray &packet, int seconds) {
        for (int i = 0; i < seconds; i++) {
            DriverDateTime::setReplayTime(now += 1000);
            Access::feed(trainer, packet);
            Access::update(trainer);
            resistance.update(&trainer, now);
            live.update(&trainer);
            live.powerControl()->update(live, &trainer, now);
            live.pulseControl()->update(live, &trainer, now);
        }
    }
};

TEST_F(MobeatzUnknownLevelTest, IsMissingEverywhereOnAMatrix) {
    Access::selectMatrix(trainer);
    Access::connectWithoutBluetooth(trainer);
    train(without, 40);
    EXPECT_EQ(150, trainer.wattsMetric().value());
    EXPECT_EQ(0, trainer.currentResistance().value()); // what homeform puts into the file, 0 is missing there
    EXPECT_FALSE(live.metric(QStringLiteral("resistance"))->available());
    EXPECT_EQ(0, resistance.reported());
    EXPECT_FALSE(live.pulseControl()->start());
    EXPECT_FALSE(live.pulseControl()->refusal().isEmpty());

    Training training;
    training.power.fill(150, 40);
    training.info.seconds = 40;
    for (int i = 0; i < 40; i++)
        training.resistance.append(live.history().series(QStringLiteral("resistance"), i, i, 1).value(0).y());
    EXPECT_FALSE(Replay::refusal(training).isEmpty());
}

TEST_F(MobeatzUnknownLevelTest, ASentLevelStaysWhenAPacketComesWithoutOne) {
    Access::selectMatrix(trainer);
    Access::connectWithoutBluetooth(trainer);
    train(with, 5);
    EXPECT_EQ(12, resistance.reported());
    train(without, 5);
    EXPECT_EQ(12, resistance.reported());
    EXPECT_EQ(12, trainer.currentResistance().value());
}

// QZ shows its estimate for the others. The control of the resistance does not believe it
TEST_F(MobeatzUnknownLevelTest, AnEstimateIsNoReport) {
    Access::selectKettler(trainer);
    Access::connectWithoutBluetooth(trainer);
    train(without, 5);
    EXPECT_GT(trainer.currentResistance().value(), 0);
    EXPECT_EQ(Evaluation::Calculated, trainer.evaluation.resistance().source);
    EXPECT_EQ(0, resistance.reported());
    train(with, 1);
    EXPECT_EQ(12, resistance.reported());
}

} // namespace
