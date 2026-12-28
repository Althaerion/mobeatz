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

/** Sends as an ICG bike, with an FTP of its own that an answer may change or not. */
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
    void ask() { readIcg(IcgPackets::ownService, IcgPackets::userDataQuestion()); }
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
    /** The tap, and the bike asks as soon as it is connected again. */
    void sendAgain() {
        transfer.send();
        bike.online = false;
        transfer.update(&bike, now += 2000);
        bike.online = true;
        transfer.update(&bike, now += 1000);
        bike.ask();
        transfer.update(&bike, now += 200);
    }
    void pass(int watt, int seconds) {
        for (int i = 0; i < seconds; i++) {
            bike.ride(watt);
            transfer.update(&bike, now += 1000);
        }
    }
};

// As the recordings show it: the question comes at once, the live values about 40 s later
TEST_F(MobeatzFtpTransferTest, TellsThatTheFtpIsOnItsWayAndThenThatItWasTaken) {
    transfer.update(&bike, now);
    EXPECT_FALSE(transfer.possible()) << "nothing tells yet that it is a bike of ICG";
    bike.ask();
    transfer.update(&bike, now += 200);
    ASSERT_EQ(1, bike.written.size());
    // 38 years, 82 kg, 250 W and 185 bpm, the rest as in the known message
    EXPECT_EQ(IcgPackets::message(2, QByteArray::fromHex("0026520200fab9014a4a")).toHex(' '), bike.written.at(0).toHex(' '));
    EXPECT_TRUE(transfer.possible());
    EXPECT_EQ("checking", transfer.state());
    EXPECT_TRUE(transfer.result().startsWith("Dein FTP ist unterwegs zum Rad.")) << qPrintable(transfer.result());
    transfer.update(&bike, now += 45000);
    EXPECT_EQ("checking", transfer.state());
    pass(60, 60);
    EXPECT_EQ("checking", transfer.state()) << "warming up";
    pass(180, 5);
    EXPECT_EQ("taken", transfer.state());
    EXPECT_EQ("Übernommen: Das Rad rechnet jetzt mit etwa 250 W.", transfer.result());
    EXPECT_EQ(1, bike.written.size());
}

TEST_F(MobeatzFtpTransferTest, ATapConnectsTheBikeAnewSoThatItAsks) {
    int wanted = 0;
    QObject::connect(&transfer, &FtpTransfer::connectionWanted, [&wanted] { wanted++; });
    pass(180, 60);
    EXPECT_TRUE(transfer.offered());
    EXPECT_TRUE(transfer.possible());
    transfer.send();
    transfer.send(); // a double tap
    EXPECT_EQ(1, wanted);
    EXPECT_TRUE(bike.written.isEmpty()) << "nothing goes to the bike without its question";
    EXPECT_EQ("connecting", transfer.state());
    // The driver is made anew, for a moment there may be none
    transfer.update(nullptr, now += 1000);
    EXPECT_TRUE(transfer.possible()) << "the card stays open";
    IcgTrainer again;
    again.online = false;
    transfer.update(&again, now += 1000);
    EXPECT_TRUE(transfer.possible());
    EXPECT_EQ("connecting", transfer.state());
    again.online = true;
    transfer.update(&again, now += 1000);
    again.ask();
    transfer.update(&again, now += 200);
    EXPECT_EQ("checking", transfer.state());
    EXPECT_EQ(1, again.written.size());
    for (int i = 0; i < 5; i++) {
        again.ride(180);
        transfer.update(&again, now += 1000);
    }
    EXPECT_EQ("taken", transfer.state());
    EXPECT_EQ(1, wanted);
}

TEST_F(MobeatzFtpTransferTest, SaysSoWhenTheBikeDoesNotAsk) {
    pass(180, 5);
    transfer.send();
    bike.online = false;
    transfer.update(&bike, now += 20000);
    bike.online = true;
    pass(180, 25);
    EXPECT_EQ("connecting", transfer.state());
    pass(180, 10);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht gesendet: Das Rad hat nach dem Verbinden nicht nach deinem FTP gefragt.", transfer.result());
    EXPECT_TRUE(bike.written.isEmpty());
}

TEST_F(MobeatzFtpTransferTest, SaysSoWhenTheBikeDoesNotComeBack) {
    pass(180, 5);
    transfer.send();
    bike.online = false;
    transfer.update(&bike, now += 59000);
    EXPECT_EQ("connecting", transfer.state());
    transfer.update(&bike, now += 1000);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht gesendet: Das Rad hat sich noch nicht wieder verbunden.", transfer.result());
    EXPECT_FALSE(transfer.offered());
    bike.online = true; // much later it asks, and gets its answer
    bike.ask();
    transfer.update(&bike, now += 1000);
    EXPECT_EQ("checking", transfer.state());
}

TEST_F(MobeatzFtpTransferTest, WarnsOfAGapOnlyInARunningTraining) {
    pass(180, 1);
    EXPECT_TRUE(transfer.interrupts());
    bike.setPaused(true);
    pass(0, 1);
    EXPECT_FALSE(transfer.interrupts());
}

TEST_F(MobeatzFtpTransferTest, SaysWhatItSends) {
    pass(180, 1);
    EXPECT_EQ("FTP 250 W, Alter 38, Gewicht 82 kg, Maximalpuls 185", transfer.contents());
    EXPECT_EQ(QString(), transfer.obstacle());
}

TEST_F(MobeatzFtpTransferTest, NotTakenWhenTheBikeGoesOnWithItsOldFtp) {
    bike.obeys = false;
    pass(180, 5);
    sendAgain();
    pass(180, 10);
    EXPECT_EQ("checking", transfer.state()) << "it may take a while";
    pass(180, 25);
    EXPECT_EQ("notTaken", transfer.state());
    EXPECT_EQ("Nicht übernommen: Das Rad rechnet weiter mit etwa 200 W.", transfer.result());
}

TEST_F(MobeatzFtpTransferTest, NotTakenNeedsNoValuesFromBefore) {
    bike.obeys = false;
    bike.ask();
    pass(180, 40);
    EXPECT_EQ("notTaken", transfer.state());
}

TEST_F(MobeatzFtpTransferTest, UnclearWithoutEnoughPower) {
    bike.ask();
    pass(60, 170);
    EXPECT_EQ("checking", transfer.state());
    pass(60, 15);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Dafür war zu wenig Leistung da.", transfer.result());
}

TEST_F(MobeatzFtpTransferTest, UnclearWhenOldAndNewFtpLookTheSame) {
    bike.ftp = 247;
    bike.obeys = false;
    pass(180, 5);
    sendAgain();
    pass(180, 40);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Das Rad rechnete schon vorher mit etwa 247 W.", transfer.result());
}

TEST_F(MobeatzFtpTransferTest, UnclearWithoutTheShareOfTheFtp) {
    bike.ftp = 0;
    bike.obeys = false;
    bike.ask();
    pass(180, 40);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Das Rad sendet keinen FTP-Anteil.", transfer.result());
}

// Then that field is something else than what we take it for
TEST_F(MobeatzFtpTransferTest, UnclearWhenTheShareFitsNoFtp) {
    bike.ask();
    for (int i = 0; i < 185; i++) {
        IcgPackets::Second second;
        second.watt = 180;
        second.ftpPercent = 20 + i * 17 % 40;
        bike.send(second);
        transfer.update(&bike, now += 1000);
    }
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Der FTP-Anteil des Rads passt zu keinem festen FTP.", transfer.result());
}

TEST_F(MobeatzFtpTransferTest, AnswersAgainAfterALostConnection) {
    bike.ask();
    pass(180, 1);
    bike.online = false;
    transfer.update(&bike, now += 200);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Die Verbindung zum Rad ist abgebrochen.", transfer.result());
    bike.online = true;
    pass(180, 10);
    EXPECT_EQ(1, bike.written.size()) << "not before it asks";
    EXPECT_EQ("unclear", transfer.state());
    bike.ask();
    pass(180, 5);
    EXPECT_EQ(2, bike.written.size());
    EXPECT_NE("Nicht prüfbar: Die Verbindung zum Rad ist abgebrochen.", transfer.result());
}

TEST_F(MobeatzFtpTransferTest, UnclearWithoutLiveValues) {
    bike.ask();
    transfer.update(&bike, now += 1000);
    transfer.update(&bike, now += 170000);
    EXPECT_EQ("checking", transfer.state());
    transfer.update(&bike, now += 11000);
    EXPECT_EQ("unclear", transfer.state());
    EXPECT_EQ("Nicht prüfbar: Das Rad sendet seit dem Verbinden keinen FTP-Anteil.", transfer.result());
}

TEST_F(MobeatzFtpTransferTest, AnswersLaterWhenTheServiceIsNotReadyYet) {
    bike.hasService = false;
    bike.ask();
    transfer.update(&bike, now += 200);
    EXPECT_EQ(QString(), transfer.state());
    bike.hasService = true;
    transfer.update(&bike, now += 200);
    EXPECT_EQ(1, bike.written.size());
    EXPECT_EQ("checking", transfer.state());
}

TEST_F(MobeatzFtpTransferTest, SendsNothingWithoutTheServiceOfIcg) {
    bike.hasService = false;
    pass(180, 5);
    EXPECT_TRUE(transfer.offered());
    EXPECT_FALSE(transfer.possible());
    transfer.send();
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
    EXPECT_EQ(QString(), transfer.state());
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
    bike.ask();
    transfer.send();
    pass(180, 1);
    EXPECT_TRUE(bike.written.isEmpty());
    EXPECT_EQ(QString(), transfer.state());
    enterPerson();
    pass(180, 1);
    EXPECT_EQ(QString(), transfer.obstacle());
    EXPECT_TRUE(bike.written.isEmpty()) << "it does not ask any more";
    transfer.send();
    EXPECT_EQ("connecting", transfer.state());
}

TEST_F(MobeatzFtpTransferTest, TheResultBelongsToOneBike) {
    bike.ask();
    pass(180, 5);
    EXPECT_EQ("taken", transfer.state());
    IcgTrainer other;
    other.ride(100);
    transfer.update(&other, now += 1000);
    EXPECT_EQ(QString(), transfer.state());
    EXPECT_EQ(QString(), transfer.result());
}

TEST_F(MobeatzFtpTransferTest, TheSimulatedBikeAsksAfterTheConnectionAndTakesOnlyAnAnswer) {
    SimulatedBike simulated;
    simulated.setPerson(90, 38);
    simulated.pressResistance(40);
    const auto ride = [&](int seconds) {
        for (int i = 0; i < seconds; i++) {
            simulated.advance(1);
            transfer.update(&simulated, now += 1000);
        }
    };
    QObject::connect(&transfer, &FtpTransfer::connectionWanted, &simulated, &SimulatedBike::connectAgain);
    ride(60);
    EXPECT_EQ("taken", transfer.state());
    EXPECT_EQ(1, simulated.answers());
    BodyData().saveFtp("170");
    ride(30);
    EXPECT_EQ(1, simulated.answers());
    EXPECT_NEAR(simulated.live().power * 100.0 / 250, simulated.live().ftpPercent, 1);
    simulated.setIgnoresUserData(true);
    transfer.send();
    ride(40);
    EXPECT_EQ("notTaken", transfer.state());
    simulated.setIgnoresUserData(false);
    transfer.send();
    ride(40);
    EXPECT_EQ("taken", transfer.state());
    EXPECT_NEAR(simulated.live().power * 100.0 / 170, simulated.live().ftpPercent, 1);
}

} // namespace
