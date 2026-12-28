#include "Tools/testsettings.h"
#include "appfunctions.h"
#include "bodydata.h"
#include "heartzones.h"
#include "icgbike.h"
#include "icgpackets.h"
#include "qzsettings.h"

#include <QTest>
#include <gtest/gtest.h>

namespace {

using IcgPackets::knownUserData;

struct Bike : IcgBike {
    QList<QByteArray> written;
    bool hasService = true;
    using IcgBike::readIcg;
    bool canWrite() const override { return hasService; }
    bool write(const QByteArray &message) override {
        written.append(message);
        return true;
    }
    void feed(const QByteArray &message) {
        for (const QByteArray &packet : IcgPackets::packets(message))
            readIcg(IcgPackets::ownService, packet);
    }
};

/** The function is on, and the person is the one in the known message. */
class MobeatzIcgBikeTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzIcgBike")};
    Bike bike;

    MobeatzIcgBikeTest() {
        settings.qsettings.clear();
        settings.activate();
        AppFunctions().switchOn(QStringLiteral("ftpTransfer"));
        QSettings stored;
        stored.setValue(HeartZones::ageKey, 42);
        stored.setValue(HeartZones::maximumKey, 184);
        EXPECT_EQ(QString(), BodyData().save("91", "", "", "226"));
    }
};

// Type and checksum are certain, the rest is as good as the one message that is known
TEST_F(MobeatzIcgBikeTest, WritesTheKnownMessageForThePersonInIt) {
    EXPECT_EQ(knownUserData().toHex(' '), IcgBike::userDataMessage({42, 91, 226, 184}).toHex(' '));
}

TEST_F(MobeatzIcgBikeTest, OnlyTheOwnValuesDifferFromTheKnownMessage) {
    const QByteArray message = IcgBike::userDataMessage({35, 70, 300, 190});
    // 35, 70, 300 and 190 are 23, 46, 01 2c and be
    EXPECT_EQ("ff 0c 02 00 23 46 02 01 2c be 01 4a 4a", message.left(13).toHex(' '));
    ASSERT_EQ(knownUserData().size(), message.size());
    EXPECT_EQ(0x55, message.at(14));
    EXPECT_EQ(IcgPackets::message(2, message.mid(3, 10)).toHex(' '), message.toHex(' '));
}

TEST_F(MobeatzIcgBikeTest, ReadsThePowerAndItsPartOfTheFtp) {
    EXPECT_FALSE(bike.takesUserData());
    bike.feed(IcgPackets::liveMessage({31, 90, 310, 150, 129}));
    EXPECT_TRUE(bike.takesUserData());
    EXPECT_EQ(310, bike.live().power);
    EXPECT_EQ(129, bike.live().ftpPercent);
    EXPECT_EQ(1, bike.liveCount());
    EXPECT_TRUE(bike.written.isEmpty()) << "it did not ask";
}

// Half a minute before the first live values
TEST_F(MobeatzIcgBikeTest, AnswersTheQuestionOfTheBikeAtOnceAndOnce) {
    bike.feed(IcgPackets::userDataQuestion());
    ASSERT_EQ(1, bike.written.size());
    EXPECT_EQ(knownUserData().toHex(' '), bike.written.at(0).toHex(' '));
    EXPECT_EQ(1, bike.answers());
    EXPECT_EQ(226, bike.answered().ftp);
    EXPECT_TRUE(bike.takesUserData()) << "the question proves it";
    bike.answer();
    bike.feed(IcgPackets::liveMessage({}));
    bike.answer();
    EXPECT_EQ(1, bike.written.size());
}

TEST_F(MobeatzIcgBikeTest, AnswersEveryQuestionWithTheValuesOfThatMoment) {
    bike.feed(IcgPackets::userDataQuestion());
    BodyData().saveFtp("300");
    bike.feed(IcgPackets::userDataQuestion());
    ASSERT_EQ(2, bike.written.size());
    EXPECT_EQ("01 2c", bike.written.at(1).mid(7, 2).toHex(' ')); // 300
    EXPECT_EQ(2, bike.answers());
}

TEST_F(MobeatzIcgBikeTest, SaysNothingWithoutTheFunction) {
    AppFunctions().switchOff(QStringLiteral("ftpTransfer"));
    bike.feed(IcgPackets::userDataQuestion());
    AppFunctions().switchOn(QStringLiteral("ftpTransfer"));
    bike.answer(); // too late, nobody asks now
    EXPECT_TRUE(bike.written.isEmpty());
    EXPECT_EQ(0, bike.answers());
}

TEST_F(MobeatzIcgBikeTest, SaysNothingAsLongAsAnythingIsMissing) {
    for (const QString &missing : {QZSettings::ftp, QZSettings::weight, HeartZones::ageKey}) {
        const QVariant value = QSettings().value(missing);
        QSettings().remove(missing);
        bike.feed(IcgPackets::userDataQuestion());
        EXPECT_TRUE(bike.written.isEmpty()) << qPrintable(missing);
        QSettings().setValue(missing, value);
    }
    bike.answer();
    EXPECT_TRUE(bike.written.isEmpty());
}

TEST_F(MobeatzIcgBikeTest, AnswersAsSoonAsItCan) {
    bike.hasService = false;
    bike.feed(IcgPackets::userDataQuestion());
    bike.answer();
    EXPECT_EQ(0, bike.answers());
    bike.hasService = true;
    bike.answer();
    EXPECT_EQ(1, bike.written.size());
    bike.answer();
    EXPECT_EQ(1, bike.written.size());
}

TEST_F(MobeatzIcgBikeTest, DoesNotAnswerAQuestionFromLongAgo) {
    bike.hasService = false;
    bike.feed(IcgPackets::userDataQuestion());
    QTest::qWait(IcgBike::answerTime + 100);
    bike.hasService = true;
    bike.answer();
    EXPECT_TRUE(bike.written.isEmpty());
}

TEST_F(MobeatzIcgBikeTest, IsNoIcgBikeWithOtherDataInSuchAService) {
    bike.feed("hello, this is some other device with the same service");
    bike.feed(QByteArray(60, char(0xFF)));
    QByteArray damaged = IcgPackets::liveMessage({});
    damaged[5] = char(damaged.at(5) + 1);
    bike.feed(damaged);
    QByteArray damagedQuestion = IcgPackets::userDataQuestion();
    damagedQuestion[3] = 4;
    bike.feed(damagedQuestion);
    bike.feed(IcgPackets::message(1, "with data"));
    bike.feed(IcgPackets::message(4, "")); // the question for the name of the phone
    bike.feed(IcgPackets::message(5, "Phone"));
    bike.readIcg(IcgPackets::powerMeasurement, IcgPackets::liveMessage({}));
    bike.readIcg(IcgPackets::powerMeasurement, IcgPackets::userDataQuestion());
    EXPECT_FALSE(bike.takesUserData());
    EXPECT_TRUE(bike.written.isEmpty());
}

TEST_F(MobeatzIcgBikeTest, ReadsOnAfterALostPacket) {
    bike.readIcg(IcgPackets::ownService, IcgPackets::packets(IcgPackets::liveMessage({})).constFirst());
    bike.feed(IcgPackets::liveMessage({31, 90, 200, 150, 100}));
    bike.feed(IcgPackets::userDataQuestion());
    bike.feed(IcgPackets::liveMessage({31, 90, 255, 150, 255})); // ff in the middle
    EXPECT_EQ(2, bike.liveCount());
    EXPECT_EQ(255, bike.live().power);
    EXPECT_EQ(1, bike.written.size());
}

} // namespace
