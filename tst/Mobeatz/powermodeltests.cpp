#include "Tools/testsettings.h"
#include "bikesimulation.h"
#include "knowntrainers.h"
#include "powermodel.h"
#include "powertraining.h"

#include <QBluetoothAddress>
#include <QBluetoothDeviceInfo>
#include <cmath>
#include <gtest/gtest.h>

namespace {

class MobeatzPowerModelTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPowerModel")};
    PowerModel model;
    qint64 now = 0;

    MobeatzPowerModelTest() {
        settings.qsettings.clear();
        settings.activate();
    }
    /** A trainer that gets heavier with the cadence: 60 rpm at level 10 are 138 W. */
    static double truth(int level, double cadence) { return cadence * std::pow(cadence / 60, 0.7) * (0.8 + 0.15 * level); }
    void ride(PowerModel &to, int level, double cadence, int seconds = 15) {
        for (int i = 0; i < seconds; i++)
            to.measured(now += 1000, level, cadence + i % 2, truth(level, cadence + i % 2));
    }
};

TEST_F(MobeatzPowerModelTest, KnowsNothingAtFirst) {
    EXPECT_FALSE(model.at(5, 60).sure());
}

TEST_F(MobeatzPowerModelTest, IsSureOnlyNearWhatItHasSeen) {
    ride(model, 8, 60);
    EXPECT_TRUE(model.at(8, 61).sure());
    EXPECT_NEAR(truth(8, 61), model.at(8, 61).power, 1);
    EXPECT_FALSE(model.at(9, 61).sure()) << "one level says nothing about the next";
    EXPECT_FALSE(model.at(8, 85).sure());
    ride(model, 9, 60);
    ride(model, 10, 60);
    EXPECT_TRUE(model.at(11, 60).sure());
    EXPECT_NEAR(truth(11, 60), model.at(11, 60).power, 3);
    EXPECT_FALSE(model.at(18, 60).sure());
    EXPECT_FALSE(model.at(11, 90).sure());
}

TEST_F(MobeatzPowerModelTest, ReckonsBetweenWhatItHasSeen) {
    for (const int level : {4, 6, 8, 11, 14})
        for (const double cadence : {55.0, 65.0, 85.0})
            ride(model, level, cadence);
    for (const double cadence : {55.0, 60.0, 70.0, 80.0}) {
        for (int level = 4; level <= 14; level++) {
            SCOPED_TRACE(testing::Message() << "level " << level << " at " << cadence);
            const PowerModel::Prediction one = model.at(level, cadence);
            EXPECT_TRUE(one.sure()) << one.error;
            EXPECT_NEAR(1, one.power / truth(level, cadence), 0.04);
        }
    }
}

TEST_F(MobeatzPowerModelTest, LearnsOnlyWhenLevelAndCadenceStay) {
    for (int i = 0; i < 60; i++)
        model.measured(now += 1000, 8, 50 + (i * 3) % 20, 120);
    for (int i = 0; i < 60; i++)
        model.measured(now += 1000, 8 + i / 3 % 2, 60, 120);
    for (int i = 0; i < 60; i++)
        model.measured(now += 1000, 8, 0, 0); // stands
    for (int i = 0; i < 60; i++)
        model.measured(now += 5000, 8, 60, 120); // hardly any packets
    for (int i = 0; i < 60; i++)
        model.measured(now += 1000, 0, 60, 120); // unknown level
    model.store();
    EXPECT_TRUE(settings.qsettings.allKeys().isEmpty());
    for (int level = 0; level < 12; level++)
        EXPECT_FALSE(model.at(level, 60).sure()) << level;
}

TEST_F(MobeatzPowerModelTest, IsStoredForEachTrainer) {
    model.load(QStringLiteral("mobeatz/power_model/one/x"));
    ride(model, 8, 60);
    model.load(QStringLiteral("mobeatz/power_model/two/x")); // another trainer
    EXPECT_FALSE(model.at(8, 60).sure());

    PowerModel later;
    later.load(QStringLiteral("mobeatz/power_model/one/x"));
    EXPECT_TRUE(later.at(8, 60).sure());
    EXPECT_NEAR(truth(8, 60.5), later.at(8, 60.5).power, 1);
}

// Something has changed at the trainer
TEST_F(MobeatzPowerModelTest, NewValuesSoonCountMoreThanOldOnes) {
    model.load(QStringLiteral("mobeatz/power_model/one/x"));
    ride(model, 8, 60, 600);
    PowerModel later;
    model.store();
    later.load(QStringLiteral("mobeatz/power_model/one/x"));
    for (int i = 0; i < 35; i++)
        later.measured(now += 1000, 8, 60.5, 100);
    EXPECT_GT(100 + (truth(8, 60.5) - 100) * 0.3, later.at(8, 60.5).power);
}

TEST_F(MobeatzPowerModelTest, IsForgottenWithTheTrainer) {
    const QString name = QStringLiteral("CTM000X0000K00001"), address = QStringLiteral("00:00:00:00:00:01");
    const QString unnamed = QStringLiteral("00:00:00:00:00:02");
    KnownTrainers::remember(address, name, QDateTime::currentDateTime());
    KnownTrainers::remember(unnamed, QStringLiteral("BIKE 1"), QDateTime::currentDateTime());
    model.load(PowerModel::folder(name, QBluetoothAddress(address)) + QStringLiteral("/x"));
    ride(model, 8, 60);
    EXPECT_EQ(PowerModel::folder(name, QBluetoothAddress(address)), PowerModel::folder(name, QBluetoothAddress(unnamed)));
    model.load(PowerModel::folder(QStringLiteral("BIKE 1"), QBluetoothAddress(unnamed)) + QStringLiteral("/x"));
    ride(model, 8, 60);
    model.store();
    const auto stored = [this] { return settings.qsettings.allKeys().filter(QStringLiteral("power_model")).size(); };
    EXPECT_EQ(2, stored());
    KnownTrainers::forget(address);
    EXPECT_EQ(1, stored());
    KnownTrainers::forget(unnamed);
    EXPECT_EQ(0, stored());
}

// 100 levels: steps of 8 and more between those that a person rides
TEST_F(MobeatzPowerModelTest, ReachesFurtherOnABike) {
    const auto truth = [](int level, double cadence) { return BikeSimulation::powerAt(level, cadence); };
    PowerModel bike(PowerModel::bikeReach);
    for (PowerModel *one : {&model, &bike})
        for (const int level : {20, 30, 42})
            for (const double cadence : {70.0, 90.0})
                for (int i = 0; i < 15; i++)
                    one->measured(now += 1000, level, cadence, truth(level, cadence));
    for (int level = 20; level <= 44; level++) {
        SCOPED_TRACE(level);
        const PowerModel::Prediction one = bike.at(level, 80);
        EXPECT_TRUE(one.sure()) << one.error;
        EXPECT_NEAR(1, one.power / truth(level, 80), 0.04);
    }
    EXPECT_FALSE(model.at(36, 80).sure()) << "the one for 25 levels";
    EXPECT_FALSE(bike.at(80, 80).sure());
    EXPECT_FALSE(bike.at(5, 80).sure());
}

TEST_F(MobeatzPowerModelTest, OneLevelSaysNothingAboutTheOthersOfABike) {
    PowerModel bike(PowerModel::bikeReach);
    for (int i = 0; i < 60; i++)
        bike.measured(now += 1000, 30, 85, BikeSimulation::powerAt(30, 85));
    EXPECT_TRUE(bike.at(30, 85).sure());
    EXPECT_FALSE(bike.at(36, 85).sure());
}

// A studio has many of them, "BIKE 1" to "BIKE 30"
TEST_F(MobeatzPowerModelTest, BikesOfOneModelShareTheirs) {
    const auto keyOf = [](const char *name) {
        PowerTrainer trainer(8);
        trainer.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(quint64(qHash(QByteArray(name)))), QLatin1String(name), 0);
        return PowerModel::keyForModel(trainer);
    };
    EXPECT_EQ(keyOf("BIKE 1"), keyOf("BIKE 23"));
    EXPECT_EQ(keyOf("IC7-BIKE-1"), keyOf("IC7-BIKE-12"));
    EXPECT_EQ(keyOf("Studio Bike 123456"), keyOf("Studio Bike 654321"));
    EXPECT_NE(keyOf("BIKE 1"), keyOf("IC7-BIKE-1"));
    EXPECT_NE(keyOf("IC5"), keyOf("IC8")) << "that is the model itself";
}

TEST_F(MobeatzPowerModelTest, WhatBikesShareGoesWithTheLastOfThem) {
    const auto remember = [](const char *address, const char *name) {
        KnownTrainers::remember(QLatin1String(address), QLatin1String(name), QDateTime::currentDateTime());
    };
    remember("00:00:00:00:00:01", "BIKE 1");
    remember("00:00:00:00:00:02", "BIKE 2");
    PowerTrainer trainer(8);
    trainer.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("BIKE 1"), 0);
    model.load(PowerModel::keyForModel(trainer));
    ride(model, 8, 60);
    model.store();
    const auto stored = [this] { return settings.qsettings.allKeys().filter(QStringLiteral("bike_model")).size(); };
    EXPECT_EQ(1, stored());
    KnownTrainers::forget(QStringLiteral("00:00:00:00:00:01"));
    EXPECT_EQ(1, stored());
    KnownTrainers::forget(QStringLiteral("00:00:00:00:00:02"));
    EXPECT_EQ(0, stored());
}

TEST_F(MobeatzPowerModelTest, HalvedValuesAreAnotherModel) {
    PowerTrainer trainer(8);
    const QString automatic = PowerModel::keyFor(trainer);
    trainer.evaluation.setMode(Evaluation::PowerHalved);
    EXPECT_NE(automatic, PowerModel::keyFor(trainer));
}

} // namespace
