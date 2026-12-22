#include "Tools/testsettings.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "devices/heartratebelt/heartratebelt.h"
#include "founddevices.h"
#include "livestate.h"
#include "pulsesource.h"
#include "statictrainer.h"

#include <gtest/gtest.h>

// What the training shows about its devices
class MobeatzDeviceStatusTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzStatus")};
    MobeatzDeviceStatusTest() { activateForDevices(settings); }
};

TEST_F(MobeatzDeviceStatusTest, ShowsTheNameOfTheTrainerAlsoInABreak) {
    LiveState live;
    EXPECT_EQ(QString(), live.trainerName());
    StaticTrainer trainer(100, 120, 60, 8);
    trainer.bluetoothDevice = foundTrainer("AA:00:00:00:00:01");
    live.update(&trainer);
    EXPECT_EQ(QStringLiteral("MX-AS 1234"), live.trainerName());
    trainer.online = false;
    live.update(&trainer);
    live.update(nullptr);
    EXPECT_EQ(QStringLiteral("MX-AS 1234"), live.trainerName());
    live.clear();
    EXPECT_EQ(QString(), live.trainerName());
}

TEST_F(MobeatzDeviceStatusTest, TellsWhereThePulseComesFrom) {
    StaticTrainer trainer(100, 120, 60, 8), withoutPulse(100, qQNaN(), 60, 8);
    heartratebelt belt;
    EXPECT_EQ(QStringLiteral("Trainer"), pulseSource(&trainer, nullptr, 0));
    EXPECT_EQ(QString(), pulseSource(&withoutPulse, nullptr, 0));
    EXPECT_EQ(QString(), pulseSource(nullptr, nullptr, 0));
    EXPECT_EQ(QStringLiteral("ANT+"), pulseSource(&trainer, nullptr, 120));

    EXPECT_EQ(QStringLiteral("Trainer"), pulseSource(&trainer, &belt, 0)); // connected, but nothing sent yet
    belt.lastHeartRateTime = QDateTime::currentDateTime();
    EXPECT_EQ(QStringLiteral("Bluetooth"), pulseSource(&trainer, &belt, 0));
    belt.lastHeartRateTime = QDateTime::currentDateTime().addSecs(-30); // taken off
    EXPECT_EQ(QStringLiteral("Trainer"), pulseSource(&trainer, &belt, 0));
}

TEST_F(MobeatzDeviceStatusTest, TheLiveStateFollowsTheSourceOfThePulse) {
    LiveState live;
    StaticTrainer trainer(100, 120, 60, 8);
    heartratebelt belt;
    live.update(&trainer, &belt);
    EXPECT_EQ(QStringLiteral("Trainer"), live.pulseSource());
    belt.lastHeartRateTime = QDateTime::currentDateTime();
    live.update(&trainer, &belt);
    EXPECT_EQ(QStringLiteral("Bluetooth"), live.pulseSource());
    // The belt goes on while the connection to the trainer is broken
    trainer.online = false;
    live.update(&trainer, &belt);
    EXPECT_EQ(QStringLiteral("Bluetooth"), live.pulseSource());
    StaticTrainer withoutPulse(100, qQNaN(), 60, 8);
    live.update(&withoutPulse, &belt);
    EXPECT_EQ(QString(), live.pulseSource());

    fakeelliptical simulator(false, false, true);
    simulator.advance(60);
    live.update(&simulator);
    EXPECT_EQ(QStringLiteral("Simulator"), live.pulseSource());
}
