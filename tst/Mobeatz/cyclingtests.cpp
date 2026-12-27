#include "Tools/testsettings.h"
#include "bodydata.h"
#include "cycling.h"
#include "livestate.h"
#include "simulatedbike.h"
#include "statictrainer.h"

#include <gtest/gtest.h>

namespace {

/** The five colors of the power and the target that a tap on one sets. */
class MobeatzCyclingTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzCycling")};
    LiveState live;
    Cycling &cycling = *live.cycling();
    MobeatzCyclingTest() {
        settings.qsettings.clear();
        settings.activate();
    }
    void enter(const char *ftp) { ASSERT_EQ(QString(), BodyData().saveFtp(QLatin1String(ftp))); }
    /** Color at this power. */
    int zoneAt(double power) {
        StaticTrainer trainer(power, 120, 80, 30);
        live.update(&trainer);
        return cycling.zone();
    }
};

TEST_F(MobeatzCyclingTest, TheColorsBeginAtTheirPartOfTheFtp) {
    enter("200");
    const QVector<std::pair<double, int>> table{{1, 1},   {110, 1}, {112, 2}, {150, 2}, {152, 3}, {180, 3},
                                                {182, 4}, {210, 4}, {212, 5}, {900, 5}};
    for (const auto &[power, zone] : table)
        EXPECT_EQ(zone, zoneAt(power)) << power;
    enter("100"); // watts are percents
    for (const auto &[power, zone] : QVector<std::pair<double, int>>{{55, 1}, {56, 2}, {75, 2}, {76, 3}, {90, 3}, {91, 4}, {105, 4}, {106, 5}})
        EXPECT_EQ(zone, zoneAt(power)) << power;
}

TEST_F(MobeatzCyclingTest, NamesTheColorsWithTheirWatts) {
    enter("200");
    zoneAt(100);
    const QStringList names{"Weiß", "Blau", "Grün", "Gelb", "Rot"};
    const QVector<int> begins{0, 112, 152, 182, 212};
    for (int zone = 1; zone <= 5; zone++) {
        EXPECT_EQ(names.at(zone - 1), cycling.name(zone));
        EXPECT_EQ(begins.at(zone - 1), cycling.from(zone));
    }
}

TEST_F(MobeatzCyclingTest, StandsStillInWhite) {
    enter("200");
    StaticTrainer trainer(0, 120, 0, 30);
    live.update(&trainer);
    EXPECT_EQ(1, cycling.zone());
}

TEST_F(MobeatzCyclingTest, HasNoColorWithoutFtpOrPower) {
    EXPECT_EQ(0, zoneAt(150));
    EXPECT_EQ(0, cycling.ftp());
    cycling.choose(3);
    EXPECT_EQ(0, cycling.targetZone());
    settings.qsettings.setValue(QStringLiteral("ftp"), 200.0); // QZ writes that by itself
    EXPECT_EQ(0, zoneAt(150));
    enter("200");
    EXPECT_EQ(2, zoneAt(150));
    EXPECT_EQ(0, zoneAt(qQNaN()));
}

TEST_F(MobeatzCyclingTest, TappingAColorAimsAtTheMiddleThenTheUpperThenTheLowerPart) {
    enter("200");
    zoneAt(100);
    cycling.choose(2);
    EXPECT_EQ(2, cycling.targetZone());
    EXPECT_EQ(Cycling::Middle, cycling.targetPart());
    EXPECT_EQ(131, cycling.targetPower()); // 65.5 %
    cycling.choose(2);
    EXPECT_EQ(Cycling::Upper, cycling.targetPart());
    EXPECT_EQ(144, cycling.targetPower()); // 71.8 %
    cycling.choose(2);
    EXPECT_EQ(Cycling::Lower, cycling.targetPart());
    EXPECT_EQ(118, cycling.targetPower()); // 59.2 %
    cycling.choose(2);
    EXPECT_EQ(Cycling::Middle, cycling.targetPart());
    cycling.choose(2);
    cycling.choose(3); // another color begins in its middle
    EXPECT_EQ(Cycling::Middle, cycling.targetPart());
    EXPECT_EQ(166, cycling.targetPower()); // 83 %
}

TEST_F(MobeatzCyclingTest, WhiteAndRedHaveOneTarget) {
    enter("250");
    zoneAt(100);
    for (int tap = 0; tap < 3; tap++) {
        cycling.choose(1);
        EXPECT_EQ(125, cycling.targetPower());
    }
    for (int tap = 0; tap < 3; tap++) {
        cycling.choose(5);
        EXPECT_EQ(280, cycling.targetPower());
    }
}

TEST_F(MobeatzCyclingTest, TheTargetFollowsTheFtpAndEndsWithTheTraining) {
    enter("200");
    zoneAt(100);
    cycling.choose(4);
    EXPECT_EQ(196, cycling.targetPower()); // 98 %
    enter("300");
    zoneAt(100);
    EXPECT_EQ(294, cycling.targetPower());
    cycling.trainingFinished();
    EXPECT_EQ(0, cycling.targetZone());
    EXPECT_EQ(0, cycling.targetPower());
}

TEST_F(MobeatzCyclingTest, KnowsABikeAlsoWhileItsConnectionIsBroken) {
    StaticTrainer trainer(100, 120, 80, 5);
    live.update(&trainer);
    EXPECT_FALSE(cycling.bike());
    SimulatedBike bike;
    bike.advance(1);
    live.update(&bike);
    EXPECT_TRUE(cycling.bike());
    live.update(nullptr);
    EXPECT_TRUE(cycling.bike());
    live.update(&trainer);
    EXPECT_FALSE(cycling.bike());
}

} // namespace
