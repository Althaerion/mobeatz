#include "Tools/testsettings.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "driveraccess.h"
#include "livestate.h"

#include <QSet>
#include <QSignalSpy>
#include <cmath>
#include <gtest/gtest.h>

namespace {

// The driver of the elliptical without its Bluetooth controller
class ConnectedTrainer : public ypooelliptical {
  public:
    ConnectedTrainer() : ypooelliptical() { TreadmillHeartRateTestAccess::selectMatrix(*this); }
    bool connected() override { return online; }
    bool online = true;
};

} // namespace

class MobeatzLiveStateTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzLiveState")};
    LiveState live;
    MobeatzLiveStateTest() {
        settings.qsettings.clear();
        settings.activate();
    }
    QString text(const char *id) { return live.metric(QLatin1String(id))->text(); }
    bool available(const char *id) { return live.metric(QLatin1String(id))->available(); }
};

TEST_F(MobeatzLiveStateTest, ShowsEveryMetricAsMissingWithoutATrainer) {
    live.update(nullptr);
    EXPECT_FALSE(live.connected());
    EXPECT_FALSE(live.running());
    EXPECT_GT(live.metrics().size(), 25);
    for (QObject *object : live.metrics()) {
        const LiveMetric *metric = qobject_cast<LiveMetric *>(object);
        EXPECT_FALSE(metric->available()) << qPrintable(metric->id());
        EXPECT_EQ(QStringLiteral("–"), metric->text()) << qPrintable(metric->id());
    }
}

TEST_F(MobeatzLiveStateTest, DescribesEveryMetric) {
    QSet<QString> ids;
    for (QObject *object : live.metrics()) {
        const LiveMetric *metric = qobject_cast<LiveMetric *>(object);
        ids.insert(metric->id());
        EXPECT_FALSE(metric->name().isEmpty()) << qPrintable(metric->id());
        EXPECT_FALSE(metric->label().isEmpty()) << qPrintable(metric->id());
        EXPECT_EQ(metric, live.metric(metric->id()));
    }
    EXPECT_EQ(live.metrics().size(), ids.size());
    EXPECT_EQ(nullptr, live.metric(QStringLiteral("unknown")));
}

TEST_F(MobeatzLiveStateTest, SortsTheMetricsIntoGroups) {
    QStringList groups;
    for (QObject *object : live.metrics()) {
        const QString group = object->property("group").toString();
        ASSERT_FALSE(group.isEmpty()) << qPrintable(object->property("id").toString());
        if (groups.isEmpty() || groups.last() != group)
            groups << group;
    }
    // Each group is one block of the list
    EXPECT_EQ(QStringList({QStringLiteral("Leistung"), QStringLiteral("Puls"), QStringLiteral("Tritt und Widerstand"),
                           QStringLiteral("Tempo und Strecke"), QStringLiteral("Zeit"), QStringLiteral("Energie"),
                           QStringLiteral("Körper")}),
              groups);
    EXPECT_EQ(QStringLiteral("Puls"), live.metric(QStringLiteral("efficiency"))->property("group").toString());
}

TEST_F(MobeatzLiveStateTest, TakesTheValuesFromThePacketsOfTheTrainer) {
    ConnectedTrainer trainer;
    // Speed 5.00 km/h, 144 steps per minute, resistance 25, 150 W. The last two bytes belong to no field.
    TreadmillHeartRateTestAccess::feed(trainer, QByteArray::fromHex("88 01 00 f4 01 90 00 90 00 19 00 96 00 64 00"));
    live.update(&trainer);

    EXPECT_TRUE(live.connected());
    EXPECT_FALSE(live.simulated());
    EXPECT_EQ(QStringLiteral("5,0"), text("speed"));
    EXPECT_EQ(QStringLiteral("72"), text("cadence"));
    EXPECT_EQ(QStringLiteral("25"), text("resistance"));
    EXPECT_EQ(QStringLiteral("150"), text("power"));
    // Not in the packet
    EXPECT_FALSE(available("heart"));
    EXPECT_FALSE(available("efficiency"));
    EXPECT_EQ(0, live.zone());
}

TEST_F(MobeatzLiveStateTest, ShowsNoPowerInsteadOfZeroWhenTheTrainerSendsNone) {
    ConnectedTrainer trainer;
    // As above without the power
    TreadmillHeartRateTestAccess::feed(trainer, QByteArray::fromHex("88 00 00 f4 01 90 00 90 00 19 00 64 00"));
    trainer.update_metrics(true, 0);
    live.update(&trainer);
    EXPECT_EQ(QStringLiteral("72"), text("cadence"));
    EXPECT_EQ(QStringLiteral("–"), text("power"));
}

TEST_F(MobeatzLiveStateTest, ShowsOldValuesAsMissingWhenTheConnectionBreaks) {
    ConnectedTrainer trainer;
    TreadmillHeartRateTestAccess::feed(trainer, QByteArray::fromHex("88 01 00 f4 01 90 00 90 00 19 00 96 00 64 00"));
    live.update(&trainer);
    ASSERT_TRUE(available("power"));
    trainer.online = false;
    live.update(&trainer);
    EXPECT_FALSE(live.connected());
    EXPECT_FALSE(available("power"));
    EXPECT_FALSE(available("cadence"));
    EXPECT_FALSE(available("resistance"));
}

TEST_F(MobeatzLiveStateTest, IsFilledByTheSimulatorOnTheSameWayAndMarksIt) {
    fakeelliptical device(false, false, true);
    for (int i = 0; i < 400; i++) {
        device.advance(1);
        live.update(&device);
    }
    EXPECT_TRUE(live.simulated());
    EXPECT_TRUE(live.running());
    EXPECT_EQ(400, live.seconds());
    EXPECT_EQ(QStringLiteral("6:40"), text("elapsed"));
    EXPECT_EQ(QString::number(qRound(device.wattsMetric().value())), text("power"));
    EXPECT_EQ(QString::number(qRound(device.currentHeart().value())), text("heart"));
    EXPECT_EQ(QStringLiteral("14"), text("resistance"));
    for (const char *id : {"efficiency", "averagePower", "maximumHeart", "distance", "calories", "speed"})
        EXPECT_TRUE(available(id)) << id;

    device.setPaused(true);
    live.update(&device);
    EXPECT_FALSE(live.running());
}

TEST_F(MobeatzLiveStateTest, SmoothsTheEfficiencyOver30Seconds) {
    fakeelliptical device(false, false, true);
    double power = 0, heart = 0;
    for (int i = 1; i <= 400; i++) {
        device.advance(1);
        live.update(&device);
        if (i > 370) {
            power += device.wattsMetric().value();
            heart += device.currentHeart().value();
        }
    }
    EXPECT_NEAR(power / heart, live.metric(QStringLiteral("efficiency"))->value(), 0.001);
    EXPECT_EQ(QLocale(QLocale::German).toString(power / heart, 'f', 2), text("efficiency"));
}

TEST_F(MobeatzLiveStateTest, KnowsTheZoneOfThePulse) {
    fakeelliptical device(false, false, true);
    device.advance(410);
    live.update(&device);
    // Without own values: 35 years, maximum 184
    EXPECT_EQ(QVariantList({92, 110, 129, 147, 166, 184}), live.zoneLimits());
    const HeartZones zones(184);
    EXPECT_EQ(zones.zoneOf(device.currentHeart().value()), live.zone());
    EXPECT_GE(live.zone(), 3);
    EXPECT_EQ(HeartZones::name(live.zone()), live.zoneName());
}

TEST_F(MobeatzLiveStateTest, KeepsTheCourseEvenWhenTheSimulatorRunsFaster) {
    fakeelliptical device(false, false, true);
    for (int i = 0; i < 900; i++) {
        device.advance(8);
        live.update(&device);
    }
    const QVariantList points = live.series(QStringLiteral("power"), 6900, 7200, 400);
    EXPECT_GT(points.size(), 295);
    for (const QVariant &point : points)
        EXPECT_FALSE(std::isnan(point.toPointF().y()));
    EXPECT_GT(live.highest(QStringLiteral("power")), 200);
}

TEST_F(MobeatzLiveStateTest, BeginsANewCourseWithANewTraining) {
    fakeelliptical device(false, false, true);
    device.advance(100);
    live.update(&device);
    device.clearStats();
    device.advance(3);
    live.update(&device);
    EXPECT_EQ(3, live.seconds());
    EXPECT_LE(live.series(QStringLiteral("power"), 0, 100, 260).size(), 4);
}

TEST_F(MobeatzLiveStateTest, ReportsAMetricOnlyWhenItChanges) {
    fakeelliptical device(false, false, true);
    device.advance(10);
    live.update(&device);
    QSignalSpy resistance(live.metric(QStringLiteral("resistance")), &LiveMetric::changed);
    QSignalSpy elapsed(live.metric(QStringLiteral("elapsed")), &LiveMetric::changed);
    device.advance(1);
    live.update(&device);
    EXPECT_EQ(0, resistance.count());
    EXPECT_EQ(1, elapsed.count());
}
