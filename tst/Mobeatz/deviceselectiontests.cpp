#include "Tools/testsettings.h"
#include "bikeaccess.h"
#include "deviceselection.h"
#include "devices/bluetooth.h"
#include "driveraccess.h"
#include "founddevices.h"
#include "knowntrainers.h"
#include "rawrecorder.h"
#include "statictrainer.h"
#include "trainerdriver.h"
#include "trainerservices.h"
#include "treadmillaccess.h"

#include <QDir>
#include <QPointer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <functional>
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

namespace {
/** What a connected treadmill has when it sends the data of an elliptical. */
void sendCrossTrainerData(bluetoothdevice *device) {
    auto *treadmill = dynamic_cast<horizontreadmill *>(device);
    ASSERT_TRUE(treadmill);
    HorizonTreadmillHeartRateTestAccess::replaceBluetooth(*treadmill);
    HorizonTreadmillHeartRateTestAccess::feed(*treadmill, QByteArray::fromHex("08 00 00 20 03 6e 00 6e 00"));
}
int secondsOf(bluetoothdevice *device) { return QTime(0, 0).secsTo(device->elapsedTime()); }
} // namespace

TEST_F(MobeatzSelectionTest, ATrainingGoesOnWithTheOtherDriver) {
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    connected(unclear);
    manager->device()->offsetElapsedTime(600);
    manager->device()->addCurrentDistance1s(2.5);
    selection->setTraining(true);
    for (const QString &driver : {TrainerDriver::crossTrainer, TrainerDriver::cycling, TrainerDriver::treadmill}) {
        selection->chooseDriver(driver);
        ASSERT_TRUE(manager->device()) << "without a device the training stands still";
        EXPECT_EQ(600, secondsOf(manager->device())) << qPrintable(driver);
        EXPECT_DOUBLE_EQ(2.5, manager->device()->currentDistance1s().value());
        EXPECT_EQ(unclear.address().toString(), connectedAddress());
    }
    EXPECT_EQ(QStringLiteral("horizontreadmill"), driverOf(manager->device()));

    // It does not answer: tried again, and still nothing is lost
    selection->chooseDriver(TrainerDriver::crossTrainer);
    QPointer<bluetoothdevice> silent = manager->device();
    for (int i = 0; i < 25; i++)
        second();
    EXPECT_TRUE(silent.isNull());
    ASSERT_TRUE(manager->device());
    EXPECT_EQ(QStringLiteral("ypooelliptical"), driverOf(manager->device()));
    EXPECT_EQ(600, secondsOf(manager->device()));
}

TEST_F(MobeatzSelectionTest, ConnectsTheSameTrainerAnewOnRequest) {
    find({unclear});
    selection->reconnect(); // none is chosen
    EXPECT_FALSE(manager->device());
    selection->chooseTrainer(unclear.address().toString());
    connected(unclear);
    QPointer<bluetoothdevice> before = manager->device();
    selection->reconnect();
    EXPECT_TRUE(before.isNull());
    find({mine, unclear});
    EXPECT_EQ(unclear.address().toString(), connectedAddress());

    connected(unclear);
    manager->device()->offsetElapsedTime(600);
    selection->setTraining(true);
    before = manager->device();
    selection->reconnect();
    EXPECT_TRUE(before.isNull());
    ASSERT_TRUE(manager->device()) << "without a device the training stands still";
    EXPECT_EQ(unclear.address().toString(), connectedAddress());
    EXPECT_EQ(600, secondsOf(manager->device()));
}

TEST_F(MobeatzSelectionTest, AGapInTheTrainingIsTriedWithoutEndAndOffersAnotherTrainer) {
    find({mine, belt});
    selection->chooseTrainer(mineAddress);
    selection->chooseBelt(belt.address().toString());
    connected(mine);
    manager->device()->offsetElapsedTime(600);
    selection->setTraining(true);
    QPointer<bluetoothdevice> strap = manager->heartRateDevice();
    ASSERT_TRUE(strap);
    for (int i = 0; i < 29; i++)
        second();
    EXPECT_FALSE(selection->lostLong());
    second();
    EXPECT_TRUE(selection->lostLong());

    // A connection that hangs is made anew, again and again
    for (int again = 0; again < 3; again++) {
        QPointer<bluetoothdevice> before = manager->device();
        for (int i = 0; i < 65; i++)
            second();
        EXPECT_TRUE(before.isNull());
        ASSERT_TRUE(manager->device());
        EXPECT_EQ(mineAddress, connectedAddress());
        EXPECT_EQ(600, secondsOf(manager->device()));
        EXPECT_TRUE(selection->lostLong());
    }

    // Nothing of it touches the belt, and its pulse reaches the driver of now
    EXPECT_EQ(strap.data(), manager->heartRateDevice());
    emit static_cast<heartratebelt *>(strap.data())->heartRate(133);
    EXPECT_EQ(133, manager->device()->currentHeart().value());

    // Another trainer goes on with the training, and has its own time to answer
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    ASSERT_TRUE(manager->device());
    EXPECT_EQ(QStringLiteral("horizontreadmill"), driverOf(manager->device()));
    EXPECT_EQ(unclear.address().toString(), connectedAddress());
    EXPECT_EQ(600, secondsOf(manager->device()));
    EXPECT_EQ(strap.data(), manager->heartRateDevice());
    second();
    EXPECT_FALSE(selection->lostLong());
    connected(unclear);
    EXPECT_FALSE(selection->lostLong());
}

TEST_F(MobeatzSelectionTest, WithoutBluetoothNothingIsMadeAnew) {
    find({mine});
    selection->chooseTrainer(mineAddress);
    connected(mine);
    selection->setTraining(true);
    selection->problemOfPhone = [] { return QStringLiteral("bluetooth"); };
    bluetoothdevice *before = manager->device();
    for (int i = 0; i < 130; i++)
        second();
    EXPECT_EQ(before, manager->device());
    EXPECT_TRUE(selection->lostLong());
}

TEST_F(MobeatzSelectionTest, ATrainingWaitsForTheNextTrainerAfterDisconnecting) {
    find({mine, unclear});
    selection->chooseTrainer(mineAddress);
    connected(mine);
    manager->device()->offsetElapsedTime(600);
    selection->setTraining(true);
    selection->releaseTrainer();
    EXPECT_FALSE(manager->device());
    EXPECT_FALSE(selection->lostLong());
    selection->chooseTrainer(unclear.address().toString());
    ASSERT_TRUE(manager->device());
    EXPECT_EQ(600, secondsOf(manager->device()));

    // Not beyond its end
    selection->releaseTrainer();
    selection->setTraining(false);
    find({mine});
    selection->chooseTrainer(mineAddress);
    ASSERT_TRUE(manager->device());
    EXPECT_EQ(0, secondsOf(manager->device()));
}

TEST_F(MobeatzSelectionTest, APausedTrainingStaysPausedWithTheOtherDriver) {
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    connected(unclear);
    manager->device()->offsetElapsedTime(600);
    manager->device()->setPaused(true);
    selection->setTraining(true);
    selection->chooseDriver(TrainerDriver::crossTrainer);
    ASSERT_TRUE(manager->device());
    EXPECT_TRUE(manager->device()->isPaused());
}

TEST_F(MobeatzSelectionTest, AutomaticChangesToTheCrossTrainerWhenItsDataArrives) {
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    second();
    EXPECT_FALSE(selection->crossTrainerSeen());
    ASSERT_NO_FATAL_FAILURE(sendCrossTrainerData(manager->device()));
    second();
    EXPECT_TRUE(selection->crossTrainerSeen());
    EXPECT_EQ(TrainerDriver::automatic, selection->trainerDriver()); // the choice is still the one of the person
    find({unclear});
    EXPECT_EQ(QStringLiteral("ypooelliptical"), driverOf(manager->device()));

    start(); // and is one at once from now on
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    EXPECT_EQ(QStringLiteral("ypooelliptical"), driverOf(manager->device()));
}

TEST_F(MobeatzSelectionTest, AutomaticChangesInTheMiddleOfATraining) {
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    selection->setTraining(true);
    ASSERT_NO_FATAL_FAILURE(sendCrossTrainerData(manager->device()));
    manager->device()->offsetElapsedTime(600);
    second();
    EXPECT_EQ(QStringLiteral("ypooelliptical"), driverOf(manager->device()));
    EXPECT_GE(secondsOf(manager->device()), 600);
}

TEST_F(MobeatzSelectionTest, AChosenTreadmillStaysOneWhateverItSends) {
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    selection->chooseDriver(TrainerDriver::treadmill);
    find({unclear});
    ASSERT_NO_FATAL_FAILURE(sendCrossTrainerData(manager->device()));
    bluetoothdevice *device = manager->device();
    second();
    second();
    EXPECT_EQ(device, manager->device());
    EXPECT_EQ(QStringLiteral("horizontreadmill"), driverOf(device));
    EXPECT_EQ(TrainerDriver::treadmill, selection->trainerDriver());
}

TEST_F(MobeatzSelectionTest, ATrainerOfTheSameModelHasTheLastChoicePreselected) {
    TrainerDriver::choose(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:09")), QStringLiteral("HORIZON 2"), TrainerDriver::crossTrainer);
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    EXPECT_EQ(QStringLiteral("ypooelliptical"), driverOf(manager->device()));
    EXPECT_EQ(TrainerDriver::crossTrainer, selection->trainerDriver());
    EXPECT_TRUE(selection->driverPreselected());
    bluetoothdevice *device = manager->device();
    selection->chooseDriver(TrainerDriver::crossTrainer); // confirmed, nothing to connect anew
    EXPECT_FALSE(selection->driverPreselected());
    EXPECT_EQ(device, manager->device());
}

TEST_F(MobeatzSelectionTest, TheDeviceKnowsWhereItsDriverCameFrom) {
    TrainerDriver::choose(unclear.address(), unclear.name(), TrainerDriver::crossTrainer);
    find({unclear});
    selection->chooseTrainer(unclear.address().toString());
    EXPECT_EQ("crosstrainer (chosen, found by the address), address ends with 00:03",
              manager->device()->property(TrainerDriver::originProperty).toString().toStdString());
}

// Every driver has a recording of its own: two of them would be two drivers
TEST_F(MobeatzSelectionTest, TellsWhetherTheServicesOfTheTrainerAreInTheRecording) {
    QTemporaryDir recordings;
    TrainerServices services;
    StaticTrainer device(100, 120, 60, 8);
    device.bluetoothDevice = mine;
    const auto told = [&] {
        RawRecorder::waitForWrites();
        selection->update(&device, now += 1000);
        return selection->deviceReport();
    };
    EXPECT_EQ(QString(), told()) << "this driver does not report them";

    device.rawRecorder.services({}, services.all());
    EXPECT_EQ(QStringLiteral("Kein Gerätebericht. Dafür muss die Rohaufzeichnung eingeschaltet sein."), told());
    RawRecorder::setFolder(recordings.path());
    EXPECT_EQ(QStringLiteral("Gerätebericht wird erstellt …"), told());
    TrainerServices::read(services.fitness);
    TrainerServices::read(services.information);
    TrainerServices::lose(services.vendor);
    EXPECT_EQ(QStringLiteral("Gerätebericht gespeichert: 3 Dienste, davon 1 nicht vollständig gelesen"), told());
    TrainerServices::read(services.vendor);
    QSignalSpy changed(selection.data(), &DeviceSelection::changed);
    EXPECT_EQ(QStringLiteral("Gerätebericht gespeichert: 3 Dienste"), told());
    EXPECT_EQ(1, changed.count());

    device.online = false;
    EXPECT_EQ(QString(), told());
    RawRecorder::setFolder(QString());
}

TEST_F(MobeatzSelectionTest, ATrainerSeenAgainAndAgainHasOneDriverAndOneRecording) {
    const QBluetoothDeviceInfo bike(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:04")), QStringLiteral("BIKE 1"), 0);
    QTemporaryDir folder;
    RawRecorder::setFolder(folder.path());
    const auto recordings = [&] {
        RawRecorder::waitForWrites();
        return QDir(folder.path()).entryList(QDir::Files).size();
    };
    const auto trainSeen = [&](const QBluetoothDeviceInfo &trainer, const std::function<void()> &packet) {
        packet();
        manager->device()->setPaused(true); // as homeform does, writes the file
        find({trainer, trainer});
        packet();
        manager->device()->clearStats();
        manager->device()->setPaused(false);
        find({trainer, trainer});
        packet();
        manager->device()->setPaused(true);
    };
    const auto feedElliptical = [&] {
        auto *device = dynamic_cast<ypooelliptical *>(manager->device());
        ASSERT_TRUE(device);
        TreadmillHeartRateTestAccess::feed(*device, QByteArray::fromHex("08 00 00 20 03 6e 00 6e 00"));
    };
    const auto feedBike = [&] {
        auto *device = dynamic_cast<npecablebike *>(manager->device());
        ASSERT_TRUE(device);
        MobeatzBikeAccess::feed(*device, QBluetoothUuid((quint16)0x2A63), QByteArray::fromHex("00 00 64 00"));
    };
    TrainerDriver::choose(unclear.address(), unclear.name(), TrainerDriver::crossTrainer);
    QSignalSpy drivers(manager.data(), &bluetooth::bluetoothDeviceConnected);
    find({unclear, bike});

    int connections = 0;
    for (int again = 0; again < 2; ++again) {
        selection->chooseTrainer(unclear.address().toString());
        ASSERT_NO_FATAL_FAILURE(trainSeen(unclear, feedElliptical));
        EXPECT_EQ(++connections, drivers.count());
        EXPECT_EQ(connections, recordings());
        selection->chooseTrainer(bike.address().toString());
        find({bike});
        ASSERT_NO_FATAL_FAILURE(trainSeen(bike, feedBike));
        EXPECT_EQ(++connections, drivers.count());
        EXPECT_EQ(connections, recordings());
    }
    RawRecorder::setFolder(QString());
}

// ---- With the simulator

#include "mobeatzapp.h"

TEST_F(MobeatzSelectionTest, TrainerAndSimulatorTakeTurns) {
    selection.reset();
    MobeatzApp app(manager.data());
    manager->deviceDiscovered(mine);
    app.devices()->chooseTrainer(mineAddress);
    ASSERT_EQ(mineAddress, connectedAddress());
    app.devices()->setTraining(true);
    QPointer<bluetoothdevice> before = manager->device();
    emit app.ftpTransfer()->connectionWanted(); // so that the bike asks for the FTP
    EXPECT_TRUE(before.isNull());
    EXPECT_EQ(mineAddress, connectedAddress());
    app.devices()->setTraining(false);

    app.startSimulation();
    EXPECT_TRUE(qobject_cast<fakeelliptical *>(manager->device()));
    EXPECT_EQ(QString(), app.devices()->trainerAddress());
    manager->deviceDiscovered(mine);
    EXPECT_TRUE(qobject_cast<fakeelliptical *>(manager->device()));

    app.devices()->chooseTrainer(mineAddress);
    EXPECT_EQ(mineAddress, connectedAddress());
    EXPECT_FALSE(QSettings().value(QZSettings::fakedevice_elliptical).toBool());
}
