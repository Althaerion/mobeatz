#include "devicelist.h"
#include "founddevices.h"
#include "knowntrainers.h"
#include "statictrainer.h"

#include <QSignalSpy>
#include <gtest/gtest.h>

namespace {
const char *const A = "AA:00:00:00:00:01", *const B = "AA:00:00:00:00:02", *const C = "AA:00:00:00:00:03";
} // namespace

class MobeatzDeviceListTest : public testing::Test {
  protected:
    DeviceList list{[](const QBluetoothDeviceInfo &device) { return device.name().startsWith(QStringLiteral("MX-AS")); }};
    qint64 now = 1000000;
    /** One second later the device was seen with this signal. */
    void hear(const char *address, int rssi) { list.seen(foundTrainer(address, rssi), now); }
    void second() {
        list.tidy(now);
        now += 1000;
    }
    QStringList order(std::initializer_list<const char *> addresses) {
        QStringList all;
        for (const char *address : addresses)
            all << QLatin1String(address);
        return all;
    }
};

TEST_F(MobeatzDeviceListTest, ShowsTheStrongestSignalFirst) {
    hear(A, -80);
    hear(B, -50);
    hear(C, -65);
    second();
    EXPECT_EQ(order({B, C, A}), list.addresses());
    EXPECT_EQ(B, list.data(list.index(0), DeviceList::AddressRole).toString().toStdString());
    EXPECT_EQ(QStringLiteral("MX-AS 1234"), list.data(list.index(0), DeviceList::NameRole).toString());
}

TEST_F(MobeatzDeviceListTest, TakesOnlyDevicesOfItsKind) {
    list.seen(foundTrainer(A, -40, "Television"), now);
    EXPECT_EQ(0, list.rowCount());
}

TEST_F(MobeatzDeviceListTest, KeepsTwoTrainersOfTheSameNameApart) {
    hear(A, -60);
    EXPECT_FALSE(list.data(list.index(0), DeviceList::SameNameRole).toBool());
    hear(B, -70);
    hear(A, -60);
    EXPECT_EQ(2, list.rowCount());
    EXPECT_TRUE(list.data(list.index(0), DeviceList::SameNameRole).toBool());
    EXPECT_TRUE(list.data(list.index(1), DeviceList::SameNameRole).toBool());
    EXPECT_EQ(B, list.device(QLatin1String(B)).address().toString().toStdString());
}

TEST_F(MobeatzDeviceListTest, ASwayingSignalDoesNotChangeTheOrder) {
    hear(A, -60);
    hear(B, -66);
    second();
    QSignalSpy moved(&list, &DeviceList::moved);
    const int sway[] = {-8, 7, -10, 9, 4, -9, 10, -6};
    for (int i = 0; i < 60; i++) {
        hear(A, -60 + sway[i % 8]);
        hear(B, -66 - sway[(i + 3) % 8]);
        second();
        ASSERT_EQ(order({A, B}), list.addresses()) << i;
    }
    EXPECT_EQ(0, moved.count());
}

TEST_F(MobeatzDeviceListTest, FollowsALastingChangeWithinSeconds) {
    hear(A, -60);
    hear(B, -80);
    second();
    int seconds = 0;
    for (; seconds < 20 && list.addresses() != order({B, A}); seconds++) { // the phone is carried from A to B
        hear(A, -80);
        hear(B, -55);
        second();
    }
    EXPECT_GE(seconds, 2);
    EXPECT_LE(seconds, 8);
}

TEST_F(MobeatzDeviceListTest, NothingMovesOrGoesWhileAFingerIsOnTheList) {
    hear(A, -60);
    hear(B, -70);
    hear(C, -80);
    second();
    list.setProperty("frozen", true);
    QSignalSpy moved(&list, &DeviceList::moved);
    for (int i = 0; i < 60; i++) {
        hear(B, -30);
        hear(C, -90);
        second();
    }
    list.seen(foundTrainer("AA:00:00:00:00:04", -20), now);
    list.tidy(now);
    EXPECT_EQ(order({A, B, C}), list.addresses().mid(0, 3));
    EXPECT_EQ(0, moved.count());

    list.setProperty("frozen", false);
    list.tidy(now);
    EXPECT_EQ(order({"AA:00:00:00:00:04", B, C}), list.addresses());
    EXPECT_GT(moved.count(), 0);
}

TEST_F(MobeatzDeviceListTest, ATrainerGoesAfterHalfAMinuteAndComesBackWithItsNewSignal) {
    hear(A, -50);
    hear(B, -60);
    second();
    for (int i = 0; i < 25; i++) { // pauses between two searches are up to 10 s
        hear(B, -60);
        second();
    }
    EXPECT_EQ(order({A, B}), list.addresses());
    for (int i = 0; i < 10; i++) {
        hear(B, -60);
        second();
    }
    EXPECT_EQ(order({B}), list.addresses());
    EXPECT_FALSE(list.device(QLatin1String(A)).isValid());

    hear(A, -90);
    second();
    EXPECT_EQ(order({B, A}), list.addresses());
    EXPECT_EQ(2, list.count());
}

TEST_F(MobeatzDeviceListTest, AnAdvertisementWithoutNameOrSignalKeepsWhatIsKnown) {
    hear(A, -50);
    hear(B, -70);
    second();
    list.seen(foundTrainer(A, 0, ""), now); // 0: not measured
    second();
    EXPECT_EQ(order({A, B}), list.addresses());
    EXPECT_EQ(QStringLiteral("MX-AS 1234"), list.device(QLatin1String(A)).name());
}

TEST_F(MobeatzDeviceListTest, ShowsTheSignalInFourBars) {
    const int rssi[] = {-45, -65, -78, -95};
    for (int i = 0; i < 4; i++) {
        DeviceList one([](const QBluetoothDeviceInfo &) { return true; });
        one.seen(foundTrainer(A, rssi[i]), now);
        EXPECT_EQ(4 - i, one.data(one.index(0), DeviceList::BarsRole).toInt()) << rssi[i];
    }
}

// ---- Known trainers

class MobeatzKnownTrainersTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzKnown")};
    MobeatzKnownTrainersTest() { activateForDevices(settings); }
    const QString a = QLatin1String(A), b = QLatin1String(B);
    const QDateTime monday{QDate(2026, 12, 14), QTime(18, 0)}, tuesday{QDate(2026, 12, 15), QTime(18, 0)};
};

TEST_F(MobeatzKnownTrainersTest, AreToldByTheirAddressNotByTheirName) {
    EXPECT_FALSE(KnownTrainers::contains(a));
    KnownTrainers::remember(a, QStringLiteral("MX-AS 1234"), monday);
    EXPECT_TRUE(KnownTrainers::contains(a));
    EXPECT_FALSE(KnownTrainers::contains(b));
    EXPECT_FALSE(KnownTrainers::contains(QString()));
}

TEST_F(MobeatzKnownTrainersTest, TheLastUsedComesFirst) {
    KnownTrainers::remember(a, QStringLiteral("One"), monday);
    KnownTrainers::remember(b, QStringLiteral("Two"), tuesday);
    ASSERT_EQ(2, KnownTrainers::all().size());
    EXPECT_EQ(b, KnownTrainers::all().at(0).address);
    KnownTrainers::remember(a, QStringLiteral("Renamed"), tuesday.addSecs(60));
    ASSERT_EQ(2, KnownTrainers::all().size());
    EXPECT_EQ(a, KnownTrainers::all().at(0).address);
    EXPECT_EQ(QStringLiteral("Renamed"), KnownTrainers::all().at(0).name);
    EXPECT_EQ(tuesday.addSecs(60), KnownTrainers::all().at(0).lastUsed);
}

TEST_F(MobeatzKnownTrainersTest, KeepFurtherItemsPerTrainer) {
    KnownTrainers::remember(a, QStringLiteral("One"), monday);
    KnownTrainers::setValue(a, QStringLiteral("mode"), QStringLiteral("raw"));
    KnownTrainers::remember(a, QStringLiteral("One"), tuesday);
    EXPECT_EQ(QStringLiteral("raw"), KnownTrainers::value(a, QStringLiteral("mode")).toString());
    EXPECT_EQ(QStringLiteral("auto"), KnownTrainers::value(b, QStringLiteral("mode"), QStringLiteral("auto")).toString());
    // An item alone does not make a trainer known
    KnownTrainers::setValue(b, QStringLiteral("mode"), QStringLiteral("raw"));
    EXPECT_FALSE(KnownTrainers::contains(b));
}

// The driver remembers the mode by the address of its device, the selection hands over a text
TEST_F(MobeatzKnownTrainersTest, ForgettingTakesTheEvaluationModeAlong) {
    const auto modesOf = [](const QString &address) {
        return QSettings().allKeys().filter(Evaluation::settingsFolder(QBluetoothAddress(address)));
    };
    for (const char *address : {A, B}) {
        const QBluetoothDeviceInfo trainer = foundTrainer(address);
        StaticTrainer device(100, 120, 60, 8);
        device.bluetoothDevice = trainer;
        device.evaluation.enable();
        device.evaluation.setMode(Evaluation::BothHalved);
        KnownTrainers::remember(trainer.address().toString(), trainer.name(), monday);
        KnownTrainers::setValue(trainer.address().toString(), QStringLiteral("other"), 1);
    }
    ASSERT_FALSE(modesOf(a).isEmpty());
    KnownTrainers::forget(a);
    EXPECT_FALSE(KnownTrainers::contains(a));
    EXPECT_FALSE(KnownTrainers::value(a, QStringLiteral("other")).isValid());
    EXPECT_TRUE(modesOf(a).isEmpty());
    EXPECT_TRUE(KnownTrainers::contains(b));
    EXPECT_FALSE(modesOf(b).isEmpty());

    StaticTrainer again(100, 120, 60, 8);
    again.bluetoothDevice = foundTrainer(A);
    again.evaluation.enable();
    EXPECT_EQ(Evaluation::Automatic, again.evaluation.mode());
}

TEST_F(MobeatzKnownTrainersTest, ForgettingWithoutAnAddressDeletesNothing) {
    KnownTrainers::remember(a, QStringLiteral("One"), monday);
    KnownTrainers::forget(QString());
    EXPECT_TRUE(KnownTrainers::contains(a));
}
