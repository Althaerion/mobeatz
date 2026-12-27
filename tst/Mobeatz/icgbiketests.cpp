#include "icgbike.h"
#include "icgpackets.h"

#include <gtest/gtest.h>

namespace {

using IcgPackets::knownUserData;

struct Bike : IcgBike {
    QList<QByteArray> written;
    using IcgBike::readIcg;
    bool canWrite() const override { return true; }
    bool write(const QByteArray &message) override {
        written.append(message);
        return true;
    }
    void feed(const QByteArray &message) {
        for (const QByteArray &packet : IcgPackets::packets(message))
            readIcg(IcgPackets::ownService, packet);
    }
};

// Type and checksum are certain, the rest is as good as the one message that is known
TEST(MobeatzIcgBikeTest, WritesTheKnownMessageForThePersonInIt) {
    EXPECT_EQ(knownUserData().toHex(' '), IcgBike::userDataMessage({42, 91, 226, 184}).toHex(' '));
}

TEST(MobeatzIcgBikeTest, OnlyTheOwnValuesDifferFromTheKnownMessage) {
    const QByteArray message = IcgBike::userDataMessage({35, 70, 300, 190});
    // 35, 70, 300 and 190 are 23, 46, 01 2c and be
    EXPECT_EQ("ff 0c 02 00 23 46 02 01 2c be 01 4a 4a", message.left(13).toHex(' '));
    ASSERT_EQ(knownUserData().size(), message.size());
    EXPECT_EQ(0x55, message.at(14));
    EXPECT_EQ(IcgPackets::message(2, message.mid(3, 10)).toHex(' '), message.toHex(' '));
}

TEST(MobeatzIcgBikeTest, ReadsThePowerAndItsPartOfTheFtp) {
    Bike bike;
    EXPECT_FALSE(bike.takesUserData());
    bike.feed(IcgPackets::liveMessage({31, 90, 310, 150, 129}));
    EXPECT_TRUE(bike.takesUserData());
    EXPECT_EQ(310, bike.live().power);
    EXPECT_EQ(129, bike.live().ftpPercent);
    EXPECT_EQ(1, bike.liveCount());
}

TEST(MobeatzIcgBikeTest, IsNoIcgBikeWithOtherDataInSuchAService) {
    Bike bike;
    bike.feed("hello, this is some other device with the same service");
    bike.feed(QByteArray(60, char(0xFF)));
    QByteArray damaged = IcgPackets::liveMessage({});
    damaged[5] = char(damaged.at(5) + 1);
    bike.feed(damaged);
    bike.feed(IcgPackets::message(5, "Phone"));
    bike.readIcg(IcgPackets::powerMeasurement, IcgPackets::liveMessage({}));
    EXPECT_FALSE(bike.takesUserData());
    EXPECT_FALSE(bike.send({42, 91, 226, 184}));
    EXPECT_TRUE(bike.written.isEmpty());
}

TEST(MobeatzIcgBikeTest, ReadsOnAfterALostPacket) {
    Bike bike;
    bike.readIcg(IcgPackets::ownService, IcgPackets::packets(IcgPackets::liveMessage({})).constFirst());
    bike.feed(IcgPackets::liveMessage({31, 90, 200, 150, 100}));
    bike.feed(IcgPackets::liveMessage({31, 90, 255, 150, 255})); // ff in the middle
    EXPECT_EQ(2, bike.liveCount());
    EXPECT_EQ(255, bike.live().power);
}

} // namespace
