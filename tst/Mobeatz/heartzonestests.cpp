#include "Tools/testsettings.h"
#include "heartzones.h"
#include "qzsettings.h"

#include <gtest/gtest.h>

// Example of the prototype: resting heart rate 58, maximum 182
TEST(MobeatzHeartZonesTest, UsesTheHeartRateReserveWhenTheRestingHeartRateIsKnown) {
    EXPECT_EQ(QVector<int>({120, 132, 145, 157, 170}), HeartZones(182, 58).limits());
}

TEST(MobeatzHeartZonesTest, UsesPercentOfTheMaximumWithoutARestingHeartRate) {
    EXPECT_EQ(QVector<int>({90, 108, 126, 144, 162}), HeartZones(180).limits());
}

TEST(MobeatzHeartZonesTest, CountsAPulseBelowTheFirstLimitAsZoneOneAndNoPulseAsNoZone) {
    const HeartZones zones(182, 58);
    EXPECT_EQ(0, zones.zoneOf(0));
    EXPECT_EQ(0, zones.zoneOf(qQNaN()));
    EXPECT_EQ(1, zones.zoneOf(70));
    EXPECT_EQ(1, zones.zoneOf(131));
    EXPECT_EQ(2, zones.zoneOf(132));
    EXPECT_EQ(5, zones.zoneOf(170));
    EXPECT_EQ(5, zones.zoneOf(210));
}

TEST(MobeatzHeartZonesTest, EstimatesTheMaximumFromTheAge) {
    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzHeartZones"));
    settings.qsettings.clear();
    settings.activate();
    QSettings().setValue(QZSettings::age, 40);
    EXPECT_EQ(180, HeartZones::current().maximum()); // 208 - 0.7 * 40
}
