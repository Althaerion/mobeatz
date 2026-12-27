#include "Tools/testsettings.h"
#include "appfunctions.h"
#include "bodydata.h"
#include "ftptransfer.h"
#include "heartzones.h"
#include "icgpackets.h"
#include "qzsettings.h"
#include "simulatedbike.h"
#include "statictrainer.h"

#include <gtest/gtest.h>

namespace {

/** Sends as an ICG bike, with an FTP of its own that a message may change or not. */
class IcgTrainer : public StaticTrainer, public IcgBike {
  public:
    IcgTrainer() : StaticTrainer(100, 120, 80, 30) {}
    BLUETOOTH_TYPE deviceType() override { return BIKE; }
    bool canWrite() const override { return hasService; }
    bool write(const QByteArray &message) override {
        written.append(message);
        if (obeys)
            ftp = uchar(message.at(7)) << 8 | uchar(message.at(8));
        return true;
    }
    void ride(int watt) {
        IcgPackets::Second second;
        second.watt = watt;
        second.ftpPercent = ftp > 0 ? qRound(watt * 100.0 / ftp) : 0;
        send(second);
    }
    void send(const IcgPackets::Second &second) {
        for (const QByteArray &packet : IcgPackets::packets(IcgPackets::liveMessage(second)))
            readIcg(IcgPackets::ownService, packet);
    }
    QList<QByteArray> written;
    bool hasService = true;
    bool obeys = true;
    int ftp = 200; // 0: it knows none
};

class MobeatzFtpTransferTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzFtpTransfer")};
    FtpTransfer transfer;
    IcgTrainer bike;
    qint64 now = 5000;

    MobeatzFtpTransferTest() {
        settings.qsettings.clear();
        settings.activate();
        AppFunctions().switchOn(QStringLiteral("ftpTransfer"));
        enterPerson();
    }
    static void enterPerson() {
        QSettings stored;
        stored.setValue(HeartZones::ageKey, 38);
        stored.setValue(HeartZones::maximumKey, 185);
        EXPECT_EQ(QString(), BodyData().save("82,4", "", "", "250"));
    }
    void pass(int watt, int seconds) {
        for (int i = 0; i < seconds; i++) {
            bike.ride(watt);
            transfer.update(&bike, now += 1000);
        }
    }
};

TEST_F(MobeatzFtpTransferTest, SendsTheDataOfThePersonOnceAndOnlyWhenAsked) {
    pass(180, 60);
    EXPECT_TRUE(transfer.offered());
    EXPECT_TRUE(transfer.possible());
    EXPECT_TRUE(bike.written.isEmpty()) << "never by itself";
    transfer.send();
    transfer.send(); // a double tap
    pass(180, 60);
    ASSERT_EQ(1, bike.written.size());
    // 38 years, 82 kg, 250 W and 185 bpm, the rest as in the known message
    EXPECT_EQ(IcgPackets::message(2, QByteArray::fromHex("0026520200fab9014a4a")).toHex(' '), bike.written.at(0).toHex(' '));
    EXPECT_EQ("taken", transfer.state());
    EXPECT_EQ("Übernommen: Das Rad rechnet jetzt mit etwa 250 W.", transfer.result());
}

TEST_F(MobeatzFtpTransferTest, SaysWhatItSends) {
    pass(180, 1);
    EXPECT_EQ("FTP 250 W, Alter 38, Gewicht 82 kg, Maximalpuls 185", transfer.contents());
    EXPECT_EQ(QString(), transfer.obstacle());
}

TEST_F(MobeatzFtpTransferTest, NotTakenWhenTheBikeGoesOnWithItsOldFtp) {
    bike.obeys = false;
    pass(180, 5);
    transfer.send();
    pass(180, 10);
    EXPECT_EQ("checking", transfer.state()) << "it may take a while";
    pass(180, 25);
    EXPECT_EQ("notTaken", transfer.state());
    EXPECT_EQ("Nicht übernommen: Das Rad rechnet weiter mit etwa 200 W.", transfer.result());
}

// The bike may have had the same FTP all along
TEST_F(MobeatzFtpTransferTest, UnclearWithoutValuesFromBeforeEvenIfTheNewFtpFits) {
    bike.ftp = 250;
    bike.obeys = false;
    pass(0, 5);
    transfer.send();
    pass(180, 5);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Das Rad rechnet mit etwa 250 W, aber vor dem Senden kamen keine Werte zum Vergleich.",
              transfer.result());
}

TEST_F(MobeatzFtpTransferTest, NotTakenNeedsNoValuesFromBefore) {
    bike.obeys = false;
    pass(0, 5);
    transfer.send();
    pass(180, 40);
    EXPECT_EQ("notTaken", transfer.state());
}

TEST_F(MobeatzFtpTransferTest, UnclearWithoutEnoughPower) {
    pass(180, 5);
    transfer.send();
    pass(0, 40);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Dafür war zu wenig Leistung da. Tritt nach dem Senden eine halbe Minute kräftig weiter.",
              transfer.result());
}

TEST_F(MobeatzFtpTransferTest, UnclearWhenOldAndNewFtpLookTheSame) {
    bike.ftp = 247;
    bike.obeys = false;
    pass(180, 5);
    transfer.send();
    pass(180, 40);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Das Rad rechnete schon vorher mit etwa 247 W.", transfer.result());
}

TEST_F(MobeatzFtpTransferTest, UnclearWithoutTheShareOfTheFtp) {
    bike.ftp = 0;
    bike.obeys = false;
    pass(180, 5);
    transfer.send();
    pass(180, 40);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Das Rad sendet keinen FTP-Anteil.", transfer.result());
}

// Then that field is something else than what we take it for
TEST_F(MobeatzFtpTransferTest, UnclearWhenTheShareFitsNoFtp) {
    pass(180, 5);
    transfer.send();
    for (int i = 0; i < 40; i++) {
        IcgPackets::Second second;
        second.watt = 180;
        second.ftpPercent = 20 + i * 17 % 40;
        bike.send(second);
        transfer.update(&bike, now += 1000);
    }
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Der FTP-Anteil des Rads passt zu keinem festen FTP.", transfer.result());
}

TEST_F(MobeatzFtpTransferTest, UnclearWhenTheConnectionBreaksAndNothingIsRepeated) {
    pass(180, 5);
    transfer.send();
    bike.online = false;
    transfer.update(&bike, now += 200);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Die Verbindung zum Rad ist abgebrochen.", transfer.result());
    bike.online = true;
    pass(180, 60);
    EXPECT_EQ(1, bike.written.size());
    EXPECT_EQ("unclear", transfer.state());
}

TEST_F(MobeatzFtpTransferTest, UnclearWhenTheBikeFallsSilent) {
    pass(180, 5);
    transfer.send();
    transfer.update(&bike, now += 31000);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Das Rad sendet keine Werte mehr.", transfer.result());
}

TEST_F(MobeatzFtpTransferTest, SendsNothingWithoutTheServiceOfIcg) {
    bike.hasService = false;
    pass(180, 5);
    EXPECT_TRUE(transfer.offered());
    EXPECT_FALSE(transfer.possible());
    transfer.send();
    EXPECT_TRUE(bike.written.isEmpty());
    EXPECT_EQ(QString(), transfer.state());
}

TEST_F(MobeatzFtpTransferTest, IsNotThereWithoutTheFunctionOrABike) {
    StaticTrainer elliptical(180, 120, 80, 30);
    transfer.update(&elliptical, now);
    EXPECT_FALSE(transfer.offered());
    transfer.update(nullptr, now);
    EXPECT_FALSE(transfer.offered());
    pass(180, 1);
    EXPECT_TRUE(transfer.offered());
    AppFunctions().switchOff(QStringLiteral("ftpTransfer"));
    transfer.send(); // before the next update
    EXPECT_TRUE(bike.written.isEmpty());
    pass(180, 1);
    EXPECT_FALSE(transfer.offered());
    EXPECT_FALSE(transfer.possible());
}

// The known message has the age and weight of a stranger. They never stand in for missing ones
TEST_F(MobeatzFtpTransferTest, AsksForWhatIsMissing) {
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::ftp, 200.0); // QZ writes that by itself
    settings.qsettings.setValue(QZSettings::weight, 75.0);
    settings.qsettings.setValue(QZSettings::age, 35.0);
    settings.qsettings.sync();
    AppFunctions().switchOn(QStringLiteral("ftpTransfer"));
    pass(180, 5);
    EXPECT_TRUE(transfer.possible());
    EXPECT_EQ("Dafür fehlen noch: FTP, Gewicht, Alter.", transfer.obstacle());
    EXPECT_EQ(QString(), transfer.contents());
    transfer.send();
    EXPECT_TRUE(bike.written.isEmpty());
    enterPerson();
    pass(180, 1);
    EXPECT_EQ(QString(), transfer.obstacle());
    transfer.send();
    EXPECT_EQ(1, bike.written.size());
}

TEST_F(MobeatzFtpTransferTest, TheResultBelongsToOneBike) {
    pass(180, 5);
    transfer.send();
    pass(180, 5);
    EXPECT_EQ("taken", transfer.state());
    IcgTrainer other;
    other.ride(100);
    transfer.update(&other, now += 1000);
    EXPECT_EQ(QString(), transfer.state());
    EXPECT_EQ(QString(), transfer.result());
}

TEST_F(MobeatzFtpTransferTest, TheSimulatedBikeTakesItOrNot) {
    SimulatedBike simulated;
    simulated.setPerson(90, 38);
    simulated.pressResistance(40);
    const auto ride = [&](int seconds) {
        for (int i = 0; i < seconds; i++) {
            simulated.advance(1);
            transfer.update(&simulated, now += 1000);
        }
    };
    ride(60);
    ASSERT_TRUE(transfer.possible());
    simulated.setIgnoresUserData(true);
    transfer.send();
    ride(40);
    EXPECT_EQ("notTaken", transfer.state());
    simulated.setIgnoresUserData(false);
    transfer.send();
    ride(40);
    EXPECT_EQ("taken", transfer.state());
}

} // namespace
