#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "founddevices.h"
#include "knowntrainers.h"
#include "simulatedbike.h"
#include "trainerdriver.h"

#include <QSignalSpy>
#include <gtest/gtest.h>

// The gate in bluetooth: which of the found trainers is connected
class MobeatzGateTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzGate")};
    QScopedPointer<bluetooth> manager;
    const QBluetoothDeviceInfo mine = foundTrainer("AA:00:00:00:00:01"), other = foundTrainer("AA:00:00:00:00:02");
    MobeatzGateTest() {
        activateForDevices(settings);
        create(QString());
    }
    ~MobeatzGateTest() override { manager->restart(); }
    void create(const QString &filterByName) {
        manager.reset(); // only one may exist
        manager.reset(new bluetooth(false, filterByName, true, true, 200, true, false, 4, 1.0, false));
        manager->homeformLoaded = true;
    }
    QString connected() { return manager->device() ? manager->device()->bluetoothDevice.address().toString() : QString(); }
};

TEST_F(MobeatzGateTest, OpenItConnectsTheFirstTrainerAsQzDoes) {
    manager->deviceDiscovered(other);
    EXPECT_EQ(other.address().toString(), connected());
}

TEST_F(MobeatzGateTest, ConnectsNothingWithoutAReleasedTrainer) {
    manager->mobeatzGate.closed = true;
    manager->deviceDiscovered(mine);
    manager->deviceDiscovered(other);
    EXPECT_FALSE(manager->device());
}

TEST_F(MobeatzGateTest, TellsTrainersOfTheSameNameByTheirAddress) {
    manager->mobeatzGate.closed = true;
    manager->mobeatzGate.trainer = mine.address();
    manager->deviceDiscovered(other);
    EXPECT_FALSE(manager->device());
    manager->deviceDiscovered(mine);
    EXPECT_EQ(mine.address().toString(), connected());
}

TEST_F(MobeatzGateTest, ConnectsAfterABreakOnlyTheSameTrainer) {
    manager->mobeatzGate.closed = true;
    manager->mobeatzGate.trainer = mine.address();
    manager->deviceDiscovered(mine);
    manager->restart(); // what the drivers without a reconnection of their own ask for
    manager->deviceDiscovered(other);
    EXPECT_FALSE(manager->device());
    manager->deviceDiscovered(mine);
    EXPECT_EQ(mine.address().toString(), connected());
}

TEST_F(MobeatzGateTest, NeitherTheFilterByNameNorAMissingBeltHoldsTheReleasedTrainerBack) {
    settings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("Belt that is off"));
    settings.qsettings.sync();
    create(QStringLiteral("Another name"));
    manager->mobeatzGate.closed = true;
    manager->mobeatzGate.trainer = mine.address();
    manager->deviceDiscovered(mine);
    EXPECT_TRUE(manager->device());
}

// QZ takes this name for a treadmill
TEST_F(MobeatzGateTest, ConnectsATrainerWithTheChosenDriverWhateverItsNameSays) {
    const QBluetoothDeviceInfo unclear = foundTrainer("AA:00:00:00:00:03", -60, "HORIZON 1"),
                               twin = foundTrainer("AA:00:00:00:00:04", -60, "HORIZON 1");
    manager->mobeatzGate.closed = true;
    const auto driverOf = [this](const QBluetoothDeviceInfo &trainer) {
        manager->restart();
        manager->mobeatzGate.trainer = trainer.address();
        manager->deviceDiscovered(trainer);
        EXPECT_EQ(trainer.address().toString(), connected());
        return manager->device() ? std::string(manager->device()->metaObject()->className()) : std::string();
    };
    EXPECT_EQ("horizontreadmill", driverOf(unclear));

    TrainerDriver::choose(unclear.address(), unclear.name(), TrainerDriver::crossTrainer);
    EXPECT_EQ("ypooelliptical", driverOf(unclear));
    EXPECT_EQ(25, manager->device()->maxResistance()); // treated like the Matrix
    manager->deviceDiscovered(unclear);                // found again while it is connected
    EXPECT_EQ("ypooelliptical", std::string(manager->device()->metaObject()->className()));
    TrainerDriver::choose(twin.address(), twin.name(), TrainerDriver::treadmill);
    EXPECT_EQ("horizontreadmill", driverOf(twin));

    TrainerDriver::choose(unclear.address(), unclear.name(), TrainerDriver::automatic);
    EXPECT_EQ("horizontreadmill", driverOf(unclear));

    TrainerDriver::choose(unclear.address(), unclear.name(), TrainerDriver::cycling);
    EXPECT_EQ("ftmsbike", driverOf(unclear));
    KnownTrainers::forget(unclear.address().toString());
    EXPECT_EQ("horizontreadmill", driverOf(unclear));
}

TEST_F(MobeatzGateTest, CyclingTakesTheDriverForTheAdvertisedServices) {
    manager->mobeatzGate.closed = true;
    const QBluetoothUuid ftms(quint16(0x1826)), cadence(quint16(0x1816)), power(quint16(0x1818)),
        icg(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e")), heart(quint16(0x180D));
    const auto driverFor = [&](const QVector<QBluetoothUuid> &services) {
        QBluetoothDeviceInfo bike = foundTrainer("AA:00:00:00:00:05", -60, "SPIN 7000");
        bike.setServiceUuids(services);
        manager->restart();
        manager->mobeatzGate.trainer = bike.address();
        TrainerDriver::choose(bike.address(), bike.name(), TrainerDriver::cycling);
        manager->deviceDiscovered(bike);
        return manager->device() ? std::string(manager->device()->metaObject()->className()) : std::string();
    };
    EXPECT_EQ("npecablebike", driverFor({cadence, power, icg})); // as the IC6
    EXPECT_EQ("npecablebike", driverFor({power}));
    EXPECT_EQ("npecablebike", driverFor({icg}));
    EXPECT_EQ("ftmsbike", driverFor({cadence, power, icg, ftms}));
    EXPECT_EQ("ftmsbike", driverFor({heart}));
    EXPECT_EQ("ftmsbike", driverFor({})); // not known before the connection
}

TEST_F(MobeatzGateTest, MakesAnythingATreadmillIfItIsChosen) {
    manager->mobeatzGate.closed = true;
    manager->mobeatzGate.trainer = mine.address();
    TrainerDriver::choose(mine.address(), mine.name(), TrainerDriver::treadmill);
    manager->deviceDiscovered(mine); // an elliptical by its name
    ASSERT_TRUE(manager->device());
    EXPECT_EQ("horizontreadmill", std::string(manager->device()->metaObject()->className()));
}

TEST_F(MobeatzGateTest, LetsTheSimulatorThrough) {
    settings.qsettings.setValue(QZSettings::fakedevice_elliptical, true);
    settings.qsettings.sync();
    manager->mobeatzGate.closed = true;
    manager->deviceDiscovered(QBluetoothDeviceInfo());
    EXPECT_TRUE(dynamic_cast<fakeelliptical *>(manager->device()));
}

TEST_F(MobeatzGateTest, TheSimulatorCanBeABike) {
    settings.qsettings.setValue(QZSettings::fakedevice_elliptical, true);
    settings.qsettings.setValue(SimulatedBike::key, true);
    settings.qsettings.sync();
    manager->mobeatzGate.closed = true;
    manager->deviceDiscovered(QBluetoothDeviceInfo());
    bluetoothdevice *bike = manager->device();
    EXPECT_TRUE(dynamic_cast<SimulatedBike *>(bike));
    manager->deviceDiscovered(QBluetoothDeviceInfo()); // the next search
    EXPECT_EQ(bike, manager->device());
    manager->restart();
    EXPECT_FALSE(manager->device());
}

TEST_F(MobeatzGateTest, ReportsEveryAdvertisementWithItsSignal) {
    manager->mobeatzGate.closed = true;
    QSignalSpy seen(manager.data(), &bluetooth::deviceSeen);
    manager->deviceDiscovered(foundTrainer("AA:00:00:00:00:01", -70));
    EXPECT_TRUE(QMetaObject::invokeMethod( // private, called by the scan
        manager.data(), "deviceUpdated", Q_ARG(QBluetoothDeviceInfo, foundTrainer("AA:00:00:00:00:01", -50)),
        Q_ARG(QBluetoothDeviceInfo::Fields, QBluetoothDeviceInfo::Field::RSSI)));
    ASSERT_EQ(2, seen.count());
    EXPECT_EQ(-70, seen.at(0).at(0).value<QBluetoothDeviceInfo>().rssi());
    EXPECT_EQ(-50, seen.at(1).at(0).value<QBluetoothDeviceInfo>().rssi());
}
