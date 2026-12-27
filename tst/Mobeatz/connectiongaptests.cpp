#include "Tools/testsettings.h"
#include "bikeaccess.h"
#include "connectiongap.h"
#include "driveraccess.h"
#include "founddevices.h"
#include "icgpackets.h"
#include "livestate.h"
#include "matrixpackets.h"
#include "treadmillaccess.h"

#include <gtest/gtest.h>

// The gap with the drivers of a treadmill, an elliptical and the bikes, each fed with its own packets. The clock of the
// drivers is the one of the test

namespace {

/** A driver without Bluetooth that is connected as the test says. */
template <class Driver> class Trainer : public Driver {
  public:
    using Driver::Driver;
    bool online = true;
    int turns = 0, seconds = 0; // of the crank, and of the trainer since it was switched on
    bool connected() override { return online; }
    /** What update() does while the trainer is connected. */
    void tick() { tick(*this); }
    double steps() { return this->StepCount.value(); }
    /** Fitness Machine Status, for the drivers of trainers that have it. */
    void tellStatus(const char *hex) { status(*this, QByteArray::fromHex(hex)); }
    void send(int watt = 150, int cadence = 90) { send(*this, watt, cadence, ++seconds); }

  private:
    void tick(ypooelliptical &trainer) { TreadmillHeartRateTestAccess::update(trainer); }
    void tick(horizontreadmill &trainer) { QMetaObject::invokeMethod(&trainer, "update"); }
    void tick(npecablebike &trainer) { MobeatzBikeAccess::tick(trainer); }
    void tick(flywheelbike &trainer) { MobeatzBikeAccess::tick(trainer); }
    void tick(ftmsbike &) { this->update_metrics(false, this->m_watt.value()); }

    void status(ypooelliptical &trainer, const QByteArray &packet) {
        TreadmillHeartRateTestAccess::feedStatus(trainer, packet);
    }
    void status(ftmsbike &trainer, const QByteArray &packet) { TreadmillHeartRateTestAccess::feedStatus(trainer, packet); }
    void status(horizontreadmill &trainer, const QByteArray &packet) {
        HorizonTreadmillHeartRateTestAccess::feedStatus(trainer, packet);
    }

    static QByteArray matrix(int watt, int cadence, int seconds) {
        MatrixPackets::Second second;
        second.watt = watt;
        second.stepsPerMinute = cadence * 2;
        QByteArray packet = MatrixPackets::crossTrainerData(second, seconds);
        if (cadence == 0)
            packet.replace(3, 2, QByteArray(2, 0)); // speed
        return packet;
    }
    void send(ypooelliptical &trainer, int watt, int cadence, int second) {
        TreadmillHeartRateTestAccess::feed(trainer, matrix(watt, cadence, second));
    }
    void send(horizontreadmill &trainer, int watt, int cadence, int second) {
        HorizonTreadmillHeartRateTestAccess::feed(trainer, matrix(watt, cadence, second));
    }
    void send(ftmsbike &trainer, int watt, int cadence, int) {
        QByteArray packet = QByteArray::fromHex("4400" "b80b"); // 30 km/h
        for (const int value : {cadence * 2, watt})
            packet.append(char(value & 0xFF)).append(char(value >> 8));
        TreadmillHeartRateTestAccess::feed(trainer, packet);
    }
    template <class Bike> void sendIcg(Bike &trainer, int watt, int cadence) {
        IcgPackets::Second second;
        second.watt = watt;
        second.cadence = cadence;
        second.heart = 0;
        for (const QByteArray &packet : IcgPackets::packets(IcgPackets::liveMessage(second)))
            MobeatzBikeAccess::feed(trainer, IcgPackets::ownService, packet);
    }
    void send(flywheelbike &trainer, int watt, int cadence, int) { sendIcg(trainer, watt, cadence); }
    void send(npecablebike &trainer, int watt, int cadence, int second) {
        sendIcg(trainer, watt, cadence);
        turns += cadence > 0;
        MobeatzBikeAccess::feed(trainer, IcgPackets::cadenceMeasurement, IcgPackets::cadencePacket(turns, turns * 1024 * 60 / 90 % 65536));
        MobeatzBikeAccess::feed(trainer, IcgPackets::powerMeasurement, IcgPackets::powerPacket(watt));
        Q_UNUSED(second)
    }
};

template <class Driver> Trainer<Driver> *create() { return new Trainer<Driver>(); }
template <> Trainer<ypooelliptical> *create() {
    auto *trainer = new Trainer<ypooelliptical>();
    TreadmillHeartRateTestAccess::connectWithoutBluetooth(*trainer);
    TreadmillHeartRateTestAccess::selectMatrix(*trainer);
    return trainer;
}
template <> Trainer<ftmsbike> *create() { return new Trainer<ftmsbike>(false, false, 4, 1.0); }
template <> Trainer<npecablebike> *create() { return new Trainer<npecablebike>(false, false); }
template <> Trainer<flywheelbike> *create() { return new Trainer<flywheelbike>(false, false); }
template <> Trainer<horizontreadmill> *create() { return new Trainer<horizontreadmill>(false, false); }

template <class Driver> class MobeatzGapTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzGap")};
    qint64 now = 1750000000000;
    QScopedPointer<Trainer<Driver>> trainer;
    ConnectionGap gap;
    LiveState live;
    int begin = -1, lost = 0, goesOn = 0;
    bool belt = false;

    void SetUp() override {
        activateForDevices(settings);
        DriverDateTime::setReplayTime(now);
        trainer.reset(create<Driver>());
        trainer->rawRecorder.setReplaying();
        trainer->bluetoothDevice = foundTrainer("AA:00:00:00:00:01");
        QObject::connect(&gap, &ConnectionGap::becamePause, &gap, [this](int clock, int seconds) {
            begin = clock;
            lost = seconds;
        });
        QObject::connect(trainer.data(), &bluetoothdevice::pausedAtTrainer, &gap, &ConnectionGap::setPausedAtTrainer);
        QObject::connect(&gap, &ConnectionGap::movingAgain, &gap, [this] {
            goesOn++;
            trainer->setPaused(false); // as the app
        });
    }
    void TearDown() override {
        trainer.reset();
        DriverDateTime::setReplayTime(0);
    }

    /** What the app does, five times a second. */
    void pass(double seconds, bool sending = true) {
        for (int i = 0; i < qRound(seconds * 5); i++) {
            DriverDateTime::setReplayTime(now += 200);
            if (trainer->online) {
                if (sending && now % 1000 == 0)
                    trainer->send();
                trainer->tick();
            }
            if (belt && now % 1000 == 0)
                trainer->heartRate(uint8_t(130 + now / 1000 % 3));
            gap.update(trainer.data());
            live.update(trainer.data());
        }
    }
    double value(const char *metric) { return live.metric(QLatin1String(metric))->value(); }
    double seconds() { return QTime(0, 0).msecsTo(trainer->elapsedTime()) / 1000.0; }
};

using Drivers = testing::Types<ypooelliptical, horizontreadmill, ftmsbike, npecablebike, flywheelbike>;
TYPED_TEST_SUITE(MobeatzGapTest, Drivers);

TYPED_TEST(MobeatzGapTest, OnlyTheTimeGoesOn) {
    this->pass(60);
    ASSERT_EQ(-1, this->begin);
    const double distance = this->trainer->odometer(), energy = this->trainer->calories().value(), power = this->value("power"),
                 work = this->trainer->jouls().value(), steps = this->trainer->steps(),
                 average = this->trainer->wattsMetric().average(), clock = this->seconds();
    const int begin = this->live.seconds();
    ASSERT_GT(distance, 0);
    ASSERT_GT(energy, 0);
    ASSERT_GT(power, 0);
    ASSERT_NEAR(60, clock, 2);

    this->belt = true;
    this->trainer->online = false;
    this->pass(100);
    for (const char *metric : {"power", "cadence", "resistance", "speed"})
        EXPECT_TRUE(std::isnan(this->value(metric))) << metric;
    EXPECT_NEAR(131, this->value("heart"), 1);
    EXPECT_NEAR(clock + 100, this->seconds(), 1);

    // Connected, but nothing was sent yet
    this->trainer->online = true;
    this->pass(3, false);
    EXPECT_TRUE(std::isnan(this->value("power")));
    EXPECT_NEAR(distance, this->trainer->odometer(), 0.002);
    this->pass(2);
    EXPECT_NEAR(power, this->value("power"), 1);
    EXPECT_NEAR(clock + 105, this->seconds(), 1);
    EXPECT_NEAR(distance, this->trainer->odometer(), distance / 60 * 4);
    EXPECT_NEAR(energy, this->trainer->calories().value(), energy / 60 * 6);
    EXPECT_NEAR(work, this->trainer->jouls().value(), work / 60 * 4);
    EXPECT_NEAR(average, this->trainer->wattsMetric().average(), 2);
    EXPECT_NEAR(steps, this->trainer->steps(), steps / 60 * 4);

    // As the views show it: a hole, and the pulse of the belt in it
    const QVariantList powers = this->live.series(QStringLiteral("power"), 0, 200, 300),
                       hearts = this->live.series(QStringLiteral("heart"), 0, 200, 300);
    for (int second = begin + 2; second < begin + 100; second++) {
        EXPECT_TRUE(std::isnan(powers.at(second).toPointF().y())) << second;
        EXPECT_NEAR(131, hearts.at(second).toPointF().y(), 1) << second;
    }
    EXPECT_GT(powers.constLast().toPointF().y(), 0);
}

TYPED_TEST(MobeatzGapTest, AfterFiveMinutesItIsAPauseFromItsBeginning) {
    this->pass(60);
    const double clock = this->seconds(), distance = this->trainer->odometer();
    this->trainer->online = false;
    this->pass(298);
    EXPECT_FALSE(this->trainer->isPaused());
    EXPECT_EQ(-1, this->begin);
    this->pass(4);
    EXPECT_TRUE(this->trainer->isPaused());
    EXPECT_NEAR(clock, this->begin, 1);
    EXPECT_NEAR(300, this->lost, 1);
    this->pass(600);
    EXPECT_NEAR(clock, this->seconds(), 1);

    // Back, but nobody pedals
    this->trainer->online = true;
    this->pass(5, false);
    this->trainer->send(0, 0);
    this->pass(1, false);
    EXPECT_EQ(0, this->goesOn);
    this->pass(10);
    EXPECT_EQ(1, this->goesOn);
    EXPECT_NEAR(clock + 10, this->seconds(), 2);
    EXPECT_NEAR(distance * 7 / 6, this->trainer->odometer(), distance / 60 * 4);
}

template <class Driver> class MobeatzTrainerPauseTest : public MobeatzGapTest<Driver> {};
using DriversWithStatus = testing::Types<ypooelliptical, horizontreadmill, ftmsbike>;
TYPED_TEST_SUITE(MobeatzTrainerPauseTest, DriversWithStatus);

TYPED_TEST(MobeatzTrainerPauseTest, APauseAtTheTrainerIsAPauseAndNoGap) {
    this->pass(60);
    const double clock = this->seconds(), distance = this->trainer->odometer();
    this->trainer->tellStatus("02 02");
    this->trainer->send(); // a last packet, just too late
    EXPECT_TRUE(this->trainer->isPaused());
    EXPECT_EQ(0, this->lost);
    this->pass(900, false); // it sends nothing, and is still connected
    EXPECT_EQ(0, this->goesOn);
    EXPECT_NEAR(clock, this->seconds(), 1);
    this->trainer->tellStatus("04");
    EXPECT_EQ(1, this->goesOn);
    EXPECT_FALSE(this->trainer->isPaused());
    this->pass(10);
    EXPECT_NEAR(clock + 10, this->seconds(), 2);
    EXPECT_NEAR(distance * 7 / 6, this->trainer->odometer(), distance / 60 * 4);

    // Without the message to go on it is enough to pedal
    this->trainer->tellStatus("02 02");
    this->pass(10, false);
    EXPECT_TRUE(this->trainer->isPaused());
    this->pass(3);
    EXPECT_EQ(2, this->goesOn);

    // The person has paused in the app: only the person goes on there
    this->trainer->setPaused(true);
    this->trainer->tellStatus("02 02");
    this->trainer->tellStatus("04");
    EXPECT_TRUE(this->trainer->isPaused());
}

using MobeatzGapPauseTest = MobeatzGapTest<ypooelliptical>;

TEST_F(MobeatzGapPauseTest, ASilentTrainerIsNoGap) {
    pass(60);
    trainer->setPaused(true); // at the trainer
    pass(900, false);
    EXPECT_EQ(-1, begin);
    EXPECT_NEAR(60, seconds(), 2);
    EXPECT_FALSE(std::isnan(value("power")));
}

TEST_F(MobeatzGapPauseTest, ATrainerThatLeavesInAPauseIsNoGapUntilTheTrainingGoesOn) {
    pass(60);
    trainer->setPaused(true);
    pass(10, false);
    trainer->online = false;
    pass(900);
    EXPECT_EQ(-1, begin);
    trainer->setPaused(false); // with the button of the app
    pass(100);
    EXPECT_NEAR(160, seconds(), 2);
    EXPECT_TRUE(std::isnan(value("power")));
    pass(210);
    EXPECT_NEAR(60, begin, 2);
}

TEST_F(MobeatzGapPauseTest, WhoGoesOnWithoutTheTrainerHasAnotherFiveMinutes) {
    pass(60);
    trainer->online = false;
    pass(310);
    ASSERT_TRUE(trainer->isPaused());
    trainer->setPaused(false);
    pass(290);
    EXPECT_FALSE(trainer->isPaused());
    EXPECT_NEAR(350, seconds(), 2);
    pass(20);
    EXPECT_TRUE(trainer->isPaused());
    EXPECT_NEAR(60, seconds(), 2);
}

TEST_F(MobeatzGapPauseTest, NothingGoesOnAfterTheEndOfTheTraining) {
    pass(60);
    trainer->online = false;
    pass(310);
    gap.trainingFinished();
    trainer->online = true;
    pass(10);
    EXPECT_EQ(0, goesOn);
}

} // namespace
