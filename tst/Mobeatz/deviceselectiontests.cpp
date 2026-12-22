#include "Tools/testsettings.h"
#include "deviceselection.h"
#include "devices/bluetooth.h"
#include "founddevices.h"
#include "knowntrainers.h"
#include "statictrainer.h"
#include "trainerdriver.h"
#include "treadmillaccess.h"

#include <QSignalSpy>
#include <gtest/gtest.h>

// The selection on top of the real class bluetooth. The devices are found by hand, there is no Bluetooth here
class MobeatzSelectionTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzSelection")};
    QScopedPointer<bluetooth> manager;
    QScopedPointer<DeviceSelection> selection;
    const QBluetoothDeviceInfo mine = foundTrainer("AA:00:00:00:00:01", -70), other = foundTrainer("AA:00:00:00:00:02", -50);
    const QString mineAddress = mine.address().toString(), otherAddress = other.address().toString();
    const QBluetoothDeviceInfo belt = foundBelt("BB:00:00:00:00:01"), sameBelt = foundBelt("BB:00:00:00:00:02");
    qint64 now = QDateTime::currentMSecsSinceEpoch();

    MobeatzSelectionTest() {
        activateForDevices(settings);
        start();
    }
    ~MobeatzSelectionTest() override { manager->restart(); }
    /** The app starts anew. */
    void start() {
        selection.reset();
        manager.reset();
        manager.reset(new bluetooth(false, QString(), true, true, 200, true, false, 4, 1.0, false));
        manager->homeformLoaded = true;
        selection.reset(new DeviceSelection(manager.data()));
        selection->setOpen(true);
    }
    void second() {
        now += 1000;
        selection->update(manager->device(), now);
    }
    void find(std::initializer_list<QBluetoothDeviceInfo> devices) {
        for (const QBluetoothDeviceInfo &device : devices)
            manager->deviceDiscovered(device);
        second();
    }
    /** The driver reports a connection to this trainer. */
    void connected(const QBluetoothDeviceInfo &trainer) {
        StaticTrainer device(100, 120, 60, 8);
        device.bluetoothDevice = trainer;
        now += 1000;
        selection->update(&device, now);
    }
    QString connectedAddress() {
        return manager->device() ? manager->device()->bluetoothDevice.address().toString() : QString();
    }
};

TEST_F(MobeatzSelectionTest, ListsTrainersAndBeltsAndConnectsNothing) {
    find({mine, other, belt, foundTrainer("CC:00:00:00:00:01", -20, "Television")});
    EXPECT_EQ(QStringList({otherAddress, mineAddress}), selection->trainers()->addresses());
    EXPECT_EQ(QStringList({belt.address().toString()}), selection->belts()->addresses());
    EXPECT_FALSE(manager->device());
    EXPECT_EQ(QString(), selection->trainerAddress());
}

TEST_F(MobeatzSelectionTest, ATapConnectsExactlyThisTrainer) {
    find({other, mine});
    selection->chooseTrainer(mineAddress);
    EXPECT_EQ(mineAddress, connectedAddress());
    EXPECT_EQ(mineAddress, selection->trainerAddress());
    EXPECT_EQ(QStringLiteral("MX-AS 1234"), selection->trainerName());
}

TEST_F(MobeatzSelectionTest, ChangesTheTrainerWithoutANewStart) {
    find({mine, other});
    selection->chooseTrainer(mineAddress);
    selection->chooseTrainer(otherAddress);
    EXPECT_EQ(otherAddress, connectedAddress());

    selection->releaseTrainer();
    EXPECT_FALSE(manager->device());
    find({mine, other});
    EXPECT_FALSE(manager->device());
    selection->chooseTrainer(mineAddress);
    EXPECT_EQ(mineAddress, connectedAddress());
}

TEST_F(MobeatzSelectionTest, AfterABreakOnlyTheSameTrainerIsConnected) {
    find({mine, other});
    selection->chooseTrainer(mineAddress);
    manager->restart();
    find({other});
    EXPECT_FALSE(manager->device());
    EXPECT_EQ(mineAddress, selection->trainerAddress());
    EXPECT_EQ(QStringLiteral("MX-AS 1234"), selection->trainerName());
    find({mine});
    EXPECT_EQ(mineAddress, connectedAddress());
}

TEST_F(MobeatzSelectionTest, RemembersATrainerOnlyOnceItWasConnected) {
    find({mine, other});
    selection->chooseTrainer(mineAddress);
    second();
    EXPECT_FALSE(KnownTrainers::contains(mineAddress));
    QSignalSpy changed(selection.data(), &DeviceSelection::changed);
    connected(mine);
    EXPECT_TRUE(KnownTrainers::contains(mineAddress));
    EXPECT_EQ(QStringList(mineAddress), selection->knownTrainers().keys());
    EXPECT_GT(changed.count(), 0);
}

TEST_F(MobeatzSelectionTest, TriesATrainerThatDoesNotAnswerAgainAndSaysSo) {
    find({mine});
    selection->chooseTrainer(mineAddress);
    second();
    EXPECT_FALSE(selection->trainerSilent());
    for (int i = 0; i < 25; i++)
        second();
    EXPECT_TRUE(selection->trainerSilent());
    EXPECT_FALSE(manager->device()); // searches again
    find({mine});
    EXPECT_EQ(mineAddress, connectedAddress());
}

TEST_F(MobeatzSelectionTest, LeavesAConnectionThatBreaksToTheDriver) {
    find({mine});
    selection->chooseTrainer(mineAddress);
    connected(mine);
    bluetoothdevice *device = manager->device();
    for (int i = 0; i < 60; i++)
        second();
    EXPECT_EQ(device, manager->device()); // it holds the training
    EXPECT_TRUE(selection->trainerSilent());
}

TEST_F(MobeatzSelectionTest, AutomaticIsOffAtFirst) {
    KnownTrainers::remember(mineAddress, QStringLiteral("MX-AS 1234"), QDateTime::currentDateTime());
    find({mine});
    second();
    EXPECT_FALSE(selection->automatic());
    EXPECT_FALSE(manager->device());
}

TEST_F(MobeatzSelectionTest, AutomaticConnectsOnlyKnownTrainersTheLastUsedFirst) {
    selection->setAutomatic(true);
    find({other});
    second();
    EXPECT_FALSE(manager->device());

    KnownTrainers::remember(otherAddress, QStringLiteral("MX-AS 1234"), QDateTime::currentDateTime().addDays(-3));
    KnownTrainers::remember(mineAddress, QStringLiteral("MX-AS 1234"), QDateTime::currentDateTime());
    start();
    EXPECT_TRUE(selection->automatic());
    find({other, mine});
    EXPECT_EQ(mineAddress, connectedAddress());
}

TEST_F(MobeatzSelectionTest, AutomaticWaitsAfterTheUserLetGoOfATrainer) {
    KnownTrainers::remember(mineAddress, QStringLiteral("MX-AS 1234"), QDateTime::currentDateTime());
    selection->setAutomatic(true);
    find({mine});
    ASSERT_EQ(mineAddress, connectedAddress());
    selection->releaseTrainer();
    find({mine});
    second();
    EXPECT_FALSE(manager->device());
}

TEST_F(MobeatzSelectionTest, TheBeltIsChosenByItsAddressAndRemembered) {
    find({belt, sameBelt});
    EXPECT_EQ(QString(), selection->beltName());
    selection->chooseBelt(sameBelt.address().toString());
    EXPECT_EQ(sameBelt.address().toString(), selection->beltAddress());
    EXPECT_EQ(sameBelt.name(), settings.qsettings.value(QZSettings::heart_rate_belt_name).toString()); // the drivers read this
    EXPECT_FALSE(manager->mobeatzGate.allowsBelt(belt));
    EXPECT_TRUE(manager->mobeatzGate.allowsBelt(sameBelt));

    start();
    EXPECT_EQ(sameBelt.address().toString(), selection->beltAddress());
    EXPECT_FALSE(manager->mobeatzGate.allowsBelt(belt));

    selection->chooseNoBelt();
    EXPECT_EQ(QString(), selection->beltName());
    EXPECT_EQ(QString(), selection->beltAddress());
    EXPECT_TRUE(QSettings().value(QZSettings::heart_rate_belt_name).toString().startsWith(QStringLiteral("Disabled")));
}

TEST_F(MobeatzSelectionTest, ABeltChosenInQzCounts) {
    find({belt});
    selection->chooseBelt(belt.address().toString());
    settings.qsettings.setValue(QZSettings::heart_rate_belt_name, QStringLiteral("Another belt"));
    settings.qsettings.sync();
    second();
    EXPECT_EQ(QStringLiteral("Another belt"), selection->beltName());
    EXPECT_EQ(QString(), selection->beltAddress());
    EXPECT_TRUE(manager->mobeatzGate.allowsBelt(foundBelt("BB:00:00:00:00:09", -50, "Another belt")));
}

TEST_F(MobeatzSelectionTest, ConnectsTheChosenBeltDuringTheTraining) {
    find({mine, belt, sameBelt});
    selection->chooseTrainer(mineAddress);
    selection->chooseBelt(sameBelt.address().toString());
    ASSERT_TRUE(manager->heartRateDevice());
    EXPECT_EQ(sameBelt.address().toString(), manager->heartRateDevice()->bluetoothDevice.address().toString());
    selection->chooseBelt(belt.address().toString());
    EXPECT_EQ(belt.address().toString(), manager->heartRateDevice()->bluetoothDevice.address().toString());
    selection->chooseNoBelt();
    EXPECT_FALSE(manager->heartRateDevice());
}

TEST_F(MobeatzSelectionTest, TellsWhyNothingIsFound) {
    QString phone = QStringLiteral("bluetooth");
    selection->problemOfPhone = [&phone] { return phone; };
    second();
    EXPECT_EQ(QStringLiteral("bluetooth"), selection->problem());
    phone.clear();
    second();
    EXPECT_EQ(QString(), selection->problem());
    EXPECT_FALSE(selection->searchedLong());
    for (int i = 0; i < 20; i++)
        second();
    EXPECT_TRUE(selection->searchedLong());
}

// ---- The driver of a trainer. QZ takes this name for a treadmill

namespace {
const QBluetoothDeviceInfo unclear = foundTrainer("AA:00:00:00:00:03", -60, "HORIZON 1");
QString driverOf(bluetoothdevice *device) {
    return device ? QString::fromLatin1(device->metaObject()->className()) : QString();
}
} // namespace

TEST_F(MobeatzSelectionTest, ConnectsTheTrainerAnewWithTheChosenDriver) {
    selection->chooseDriver(TrainerDriver::crossTrainer); // no trainer yet
    find({unclear, mine});
    selection->chooseTrainer(unclear.address().toString());
    EXPECT_EQ(QStringLiteral("horizontreadmill"), driverOf(manager->device()));
    EXPECT_EQ(TrainerDriver::automatic, selection->trainerDriver());

    selection->chooseDriver(TrainerDriver::crossTrainer);
    EXPECT_EQ(TrainerDriver::crossTrainer, selection->trainerDriver());
    EXPECT_FALSE(manager->device());
    EXPECT_EQ(unclear.address().toString(), selection->trainerAddress());
    find({mine, unclear});
    EXPECT_EQ(QStringLiteral("ypooelliptical"), driverOf(manager->device()));
    EXPECT_EQ(unclear.address().toString(), connectedAddress());

    bluetoothdevice *device = manager->device();
    selection->chooseDriver(TrainerDriver::crossTrainer); // nothing new
    EXPECT_EQ(device, manager->device());
    selection->chooseDriver(TrainerDriver::automatic);
    find({unclear});
    EXPECT_EQ(QStringLiteral("horizontreadmill"), driverOf(manager->device()));
}

TEST_F(MobeatzSelectionTest, KeepsTheDriverDuringATraining) {
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    bluetoothdevice *device = manager->device();
    selection->setTraining(true);
    selection->chooseDriver(TrainerDriver::crossTrainer);
    EXPECT_EQ(device, manager->device());
    EXPECT_EQ(TrainerDriver::automatic, selection->trainerDriver());
    manager->restart(); // a break of the connection
    find({unclear});
    EXPECT_EQ(QStringLiteral("horizontreadmill"), driverOf(manager->device()));
    selection->setTraining(false);
    selection->chooseDriver(TrainerDriver::crossTrainer);
    EXPECT_EQ(TrainerDriver::crossTrainer, selection->trainerDriver());
}

TEST_F(MobeatzSelectionTest, ProposesTheCrossTrainerOnlyForATreadmillThatSendsItsData) {
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    horizontreadmill treadmill(false, false);
    treadmill.bluetoothDevice = unclear;
    treadmill.rawRecorder.setReplaying(); // counts as connected
    const auto proposed = [&](bluetoothdevice *device) {
        selection->update(device, now += 1000);
        return selection->crossTrainerProposed();
    };
    EXPECT_FALSE(proposed(&treadmill));
    HorizonTreadmillHeartRateTestAccess::feed(treadmill, QByteArray::fromHex("08 00 00 20 03 6e 00 6e 00"));
    QSignalSpy changed(selection.data(), &DeviceSelection::changed);
    EXPECT_TRUE(proposed(&treadmill));
    EXPECT_EQ(1, changed.count());
    EXPECT_EQ(QStringLiteral("horizontreadmill"), driverOf(manager->device())); // nothing happens by itself

    selection->chooseDriver(TrainerDriver::automatic); // the user wants it to stay
    EXPECT_FALSE(selection->crossTrainerProposed());
    EXPECT_FALSE(proposed(&treadmill));
    EXPECT_TRUE(manager->device());
}

// ---- With the simulator

#include "mobeatzapp.h"

TEST_F(MobeatzSelectionTest, TrainerAndSimulatorTakeTurns) {
    selection.reset();
    MobeatzApp app(manager.data());
    manager->deviceDiscovered(mine);
    app.devices()->chooseTrainer(mineAddress);
    ASSERT_EQ(mineAddress, connectedAddress());

    app.startSimulation();
    EXPECT_TRUE(qobject_cast<fakeelliptical *>(manager->device()));
    EXPECT_EQ(QString(), app.devices()->trainerAddress());
    manager->deviceDiscovered(mine);
    EXPECT_TRUE(qobject_cast<fakeelliptical *>(manager->device()));

    app.devices()->chooseTrainer(mineAddress);
    EXPECT_EQ(mineAddress, connectedAddress());
    EXPECT_FALSE(QSettings().value(QZSettings::fakedevice_elliptical).toBool());
}
