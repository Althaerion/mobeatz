#include "livehistory.h"

#include <cmath>
#include <gtest/gtest.h>

namespace {

const QString power(QStringLiteral("power"));

LiveHistory ramp(int seconds) {
    LiveHistory history;
    for (int s = 0; s < seconds; s++)
        history.append(s, {{power, s}});
    return history;
}

} // namespace

TEST(MobeatzLiveHistoryTest, ReturnsEverySecondWhileTheWindowIsShort) {
    const QVector<QPointF> points = ramp(100).series(power, 40, 99, 260);
    ASSERT_EQ(60, points.size());
    EXPECT_EQ(QPointF(40, 40), points.first());
    EXPECT_EQ(QPointF(99, 99), points.last());
}

TEST(MobeatzLiveHistoryTest, CondensesALongTrainingAndStillEndsAtTheLatestValue) {
    const QVector<QPointF> points = ramp(7200).series(power, 0, 7199, 260);
    EXPECT_LE(points.size(), 260);
    EXPECT_GE(points.size(), 100);
    EXPECT_EQ(QPointF(7199, 7199), points.last());
    for (const QPointF &point : points)
        EXPECT_NEAR(point.x(), point.y(), 0.01);
}

// Otherwise the curve would flicker while it glides by
TEST(MobeatzLiveHistoryTest, KeepsThePointsOfThePastWhileTheWindowMovesOn) {
    const LiveHistory history = ramp(3000);
    const QVector<QPointF> before = history.series(power, 1000, 2000, 260);
    const QVector<QPointF> after = history.series(power, 1003, 2003, 260);
    EXPECT_TRUE(after.contains(before.at(100)));
}

TEST(MobeatzLiveHistoryTest, KeepsAMissingValueAsAGap) {
    LiveHistory history;
    history.append(0, {{power, 100}});
    history.append(1, {{power, qQNaN()}});
    history.append(2, {{power, 120}});
    const QVector<QPointF> points = history.series(power, 0, 2, 260);
    ASSERT_EQ(3, points.size());
    EXPECT_TRUE(std::isnan(points.at(1).y()));
    EXPECT_DOUBLE_EQ(120, history.highest(power));
}

TEST(MobeatzLiveHistoryTest, FillsAShortDelayAndLeavesALongOneOpen) {
    LiveHistory history;
    history.append(0, {{power, 100}});
    history.append(4, {{power, 140}});
    history.append(60, {{power, 200}});
    const QVector<QPointF> points = history.series(power, 0, 60, 260);
    ASSERT_EQ(61, points.size());
    EXPECT_DOUBLE_EQ(120, points.at(2).y());
    EXPECT_TRUE(std::isnan(points.at(30).y()));
}

TEST(MobeatzLiveHistoryTest, AveragesTheLastSecondsWithoutTheGaps) {
    LiveHistory history = ramp(10);
    history.append(10, {{power, qQNaN()}});
    EXPECT_DOUBLE_EQ(8.5, history.average(power, 3));
    EXPECT_TRUE(std::isnan(history.average(QStringLiteral("heart"), 3)));
}
