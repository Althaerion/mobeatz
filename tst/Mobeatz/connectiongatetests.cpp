#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "founddevices.h"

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

TEST_F(MobeatzGateTest, LetsTheSimulatorThrough) {
    settings.qsettings.setValue(QZSettings::fakedevice_elliptical, true);
    settings.qsettings.sync();
    manager->mobeatzGate.closed = true;
    manager->deviceDiscovered(QBluetoothDeviceInfo());
    EXPECT_TRUE(dynamic_cast<fakeelliptical *>(manager->device()));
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
