#include "Tools/testsettings.h"
#include "founddevices.h"
#include "knowntrainers.h"
#include "trainerdriver.h"

#include <gtest/gtest.h>

using namespace TrainerDriver;

// Which choice of the Geräteart applies to a trainer. Names and addresses are invented
class MobeatzDriverChoiceTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzDriverChoice")};
    const QBluetoothAddress a{QStringLiteral("AA:00:00:00:00:01")}, b{QStringLiteral("AA:00:00:00:00:02")},
        c{QStringLiteral("AA:00:00:00:00:03")};
    const QString serial = QStringLiteral("CTM550X0000X12345"), twin = QStringLiteral("CTM550X0000X54321"),
                  bike = QStringLiteral("BIKE 1");
    MobeatzDriverChoiceTest() { activateForDevices(settings); }

    static void expect(const QString &driver, Origin origin, const Choice &choice) {
        EXPECT_EQ(driver.toStdString(), choice.driver.toStdString());
        EXPECT_EQ(origin, choice.origin);
    }
    /** What an earlier version of the app has stored. */
    static void storedBefore(const QBluetoothAddress &address, const QString &name, const QString &driver, int day) {
        KnownTrainers::remember(address.toString(), name, QDateTime(QDate(2026, 12, day), QTime(18, 0)));
        KnownTrainers::setValue(address.toString(), QStringLiteral("driver"), driver);
    }
    static QString forcedFor(const char *address, const QString &name) {
        return forced(foundTrainer(address, -60, qPrintable(name)));
    }
};

TEST_F(MobeatzDriverChoiceTest, IsAutomaticAtFirst) {
    expect(automatic, NoChoice, choice(a, serial));
    expect(automatic, NoChoice, choice(QBluetoothAddress(), QString()));
}

TEST_F(MobeatzDriverChoiceTest, TheSameNameWithANewAddressKeepsTheChoice) {
    choose(a, serial, crossTrainer);
    expect(crossTrainer, ByName, choice(a, serial));
    expect(crossTrainer, ByName, choice(b, serial));
    // The last choice counts, at every address
    choose(b, serial, treadmill);
    expect(treadmill, ByName, choice(a, serial));
    expect(treadmill, ByName, choice(c, serial));
}

TEST_F(MobeatzDriverChoiceTest, ANameWithoutASerialNumberCountsOnlyWithItsAddress) {
    choose(a, bike, cycling);
    choose(b, bike, treadmill);
    expect(cycling, ByAddress, choice(a, bike));
    expect(treadmill, ByAddress, choice(b, bike));
    for (const char *name : {"BIKE 1", "MX-AS 1234", "IC5", ""})
        EXPECT_FALSE(KnownTrainers::namesOneDevice(QLatin1String(name))) << name;
    EXPECT_TRUE(KnownTrainers::namesOneDevice(serial));
}

TEST_F(MobeatzDriverChoiceTest, ChoicesOfEarlierVersionsStillApply) {
    storedBefore(a, bike, crossTrainer, 20);
    expect(crossTrainer, ByAddress, choice(a, bike));
    // Chosen several times because the address had changed: the trainer used last
    storedBefore(b, serial, automatic, 21);
    storedBefore(c, serial, crossTrainer, 22);
    expect(crossTrainer, ByName, choice(b, serial));
    // Without a name, it was never connected afterwards
    KnownTrainers::setValue(QStringLiteral("AA:00:00:00:00:04"), QStringLiteral("driver"), crossTrainer);
    expect(crossTrainer, ByAddress, choice(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:04")), QStringLiteral("HORIZON 1")));
    // A choice of now is newer
    choose(b, serial, treadmill);
    expect(treadmill, ByName, choice(c, serial));
}

TEST_F(MobeatzDriverChoiceTest, AnAdvertisementWithoutANameKeepsTheChoice) {
    choose(a, serial, crossTrainer);
    expect(crossTrainer, ByAddress, choice(a, QString()));
}

TEST_F(MobeatzDriverChoiceTest, TheLastChoiceForTheSameModelIsPreselectedAndNotStored) {
    choose(a, serial, crossTrainer);
    expect(crossTrainer, SameModel, choice(b, twin));
    expect(automatic, NoChoice, choice(b, twin + QStringLiteral("0")));          // longer
    expect(automatic, NoChoice, choice(b, QStringLiteral("CTM660X0000X54321"))); // another start
    choose(a, serial, treadmill);
    expect(treadmill, SameModel, choice(b, twin));
    // An own choice wins from then on
    choose(b, twin, automatic);
    expect(automatic, ByName, choice(b, twin));
    expect(treadmill, ByName, choice(a, serial));

    choose(c, QStringLiteral("BIKE 11"), cycling);
    expect(cycling, SameModel, choice(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:05")), QStringLiteral("BIKE 12")));
}

TEST_F(MobeatzDriverChoiceTest, ForgettingATrainerForgetsItsChoiceAtEveryAddress) {
    choose(a, serial, crossTrainer);
    choose(b, serial, crossTrainer);
    choose(c, bike, cycling);
    KnownTrainers::forget(a.toString());
    expect(automatic, NoChoice, choice(b, serial));
    expect(cycling, ByAddress, choice(c, bike));
}

TEST_F(MobeatzDriverChoiceTest, QzDecidesUnlessAnotherKindIsWanted) {
    const char *address = "AA:00:00:00:00:01";
    EXPECT_EQ(QString(), forcedFor(address, serial)); // a treadmill for QZ
    choose(a, serial, treadmill);
    EXPECT_EQ(QString(), forcedFor(address, serial));
    choose(a, serial, cycling);
    EXPECT_EQ(cycling, forcedFor(address, serial));
    choose(a, QStringLiteral("IC BIKE"), cycling); // a bike with a driver of its own
    EXPECT_EQ(QString(), forcedFor(address, QStringLiteral("IC BIKE")));
    choose(a, QStringLiteral("IC BIKE"), treadmill);
    EXPECT_EQ(treadmill, forcedFor(address, QStringLiteral("IC BIKE")));
    EXPECT_EQ(QString(), forced(QBluetoothDeviceInfo())); // the simulator
}

TEST_F(MobeatzDriverChoiceTest, AutomaticMakesATreadmillThatSentCrossTrainerDataACrossTrainer) {
    crossTrainerDataSeen(a, serial);
    EXPECT_EQ(crossTrainer, forcedFor("AA:00:00:00:00:01", serial));
    EXPECT_EQ(crossTrainer, forcedFor("AA:00:00:00:00:02", serial)); // with a new address
    EXPECT_EQ(QString(), forcedFor("AA:00:00:00:00:03", twin));
    expect(automatic, NoChoice, choice(a, serial));
    choose(a, serial, automatic);
    EXPECT_EQ(crossTrainer, forcedFor("AA:00:00:00:00:01", serial));
    // The person knows better
    choose(a, serial, treadmill);
    EXPECT_EQ(QString(), forcedFor("AA:00:00:00:00:01", serial));
}

TEST_F(MobeatzDriverChoiceTest, TheDescriptionTellsTheOriginButNotTheAddress) {
    choose(a, serial, crossTrainer);
    EXPECT_EQ("crosstrainer (chosen, found by the name), address ends with 00:02", description(b, serial).toStdString());
    EXPECT_EQ("crosstrainer (preselected, chosen for the same model), address ends with 00:03",
              description(c, twin).toStdString());
    EXPECT_FALSE(description(a, serial).contains(QStringLiteral("AA:00")));
    EXPECT_FALSE(description(a, serial).contains(serial));
}
