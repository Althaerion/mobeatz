#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "mobeatz/driverdatetime.h"
#include "driveraccess.h"
#include "statictrainer.h"
#include "trainingfiles.h"
#include "trainingstore.h"

#include <cmath>
#include <gtest/gtest.h>

// The seconds of a training: the same in the live state, in the file and in all that refers to them

namespace {

const QDateTime evening(QDate(2026, 12, 21), QTime(18, 30));

class MobeatzTimelineTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTimeline")};
    QTemporaryDir folder;
    LiveState live;
    MobeatzTimelineTest() {
        settings.qsettings.clear();
        settings.activate();
    }
    /** Stands still for some seconds, then pedals. */
    void train(StaticTrainer &trainer, int standing, int pedaling) {
        for (int second = 0; second < standing + pedaling; second++) {
            const bool pedals = second >= standing;
            trainer.setMotion(pedals ? 8 : 0, pedals ? 60 : 0);
            trainer.setSeconds(second);
            live.update(&trainer);
        }
    }
};

TEST_F(MobeatzTimelineTest, BeginsWithTheFirstMovementLikeTheFile) {
    StaticTrainer trainer(100, 120, 60, 6);
    train(trainer, 20, 31);
    const Training stored = Training::read(writeTraining(folder.filePath("a.fit"), trainingLines(evening, 51, [](int second) {
        return second < 20 ? TrainingSecond{0, 90, 0, 6} : TrainingSecond();
    })));
    ASSERT_EQ(31, stored.info.seconds);
    EXPECT_EQ(30, live.seconds()); // the last one, they count from 0
    EXPECT_EQ(QStringLiteral("0:30"), live.metric(QStringLiteral("elapsed"))->text());
}

TEST_F(MobeatzTimelineTest, StandsStillBeforeTheFirstMovement) {
    StaticTrainer trainer(0, 90, 0, 6);
    train(trainer, 20, 0);
    EXPECT_EQ(0, live.seconds());
    EXPECT_TRUE(live.running());
}

// Later on standing still is part of the training
TEST_F(MobeatzTimelineTest, CountsStandingStillInBetween) {
    StaticTrainer trainer(100, 120, 60, 6);
    train(trainer, 5, 11);
    trainer.setMotion(0, 0);
    trainer.setSeconds(25);
    live.update(&trainer);
    EXPECT_EQ(20, live.seconds());
}

TEST_F(MobeatzTimelineTest, StandingAfterAReconnectionBelongsToTheTraining) {
    StaticTrainer trainer(100, 120, 60, 6), again(0, 120, 0, 6);
    train(trainer, 5, 11);
    live.update(nullptr);
    again.setMotion(0, 0);
    train(again, 7, 4);
    EXPECT_EQ(10, live.seconds());
}

TEST_F(MobeatzTimelineTest, PutsAChangedEvaluationAtTheSecondOfTheFile) {
    TrainingStore store(folder.path());
    StaticTrainer trainer(100, 120, 60, 6);
    train(trainer, 20, 31);
    store.track(live, QString(), {{0, Evaluation::Automatic}, {5, Evaluation::PowerHalved}, {35, Evaluation::BothHalved}});
    const QVector<Evaluation::Change> modes = store.info(storeTraining(store, evening)).modes;
    ASSERT_EQ(2, modes.size());
    EXPECT_EQ(0, modes.at(0).second);
    EXPECT_EQ(Evaluation::PowerHalved, modes.at(0).mode);
    EXPECT_EQ(15, modes.at(1).second);
}

// QZ starts a program with the button, but nobody has pedaled yet
TEST_F(MobeatzTimelineTest, APlanWaitsForTheFirstMovement) {
    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    ResistanceControl control;
    QScopedPointer<trainprogram> program;
    live.plan()->connectTo(&control, [&](const QList<trainrow> &rows, const QString &) {
        program.reset(new trainprogram(rows, &manager));
        return program.data();
    });
    TrainingPlan plan;
    plan.id = QStringLiteral("test");
    plan.name = QStringLiteral("Test");
    plan.groups = {PlanGroup{1, {PlanSection{300, PlanSection::Zone, 2}}}};
    ASSERT_TRUE(live.plan()->load(plan));
    program->restart();
    StaticTrainer trainer(100, 120, 60, 6);
    train(trainer, 5, 0);
    program->increaseElapsedTime(60); // a minute goes by
    live.update(&trainer);
    EXPECT_FALSE(live.plan()->started());
    trainer.setMotion(8, 60);
    trainer.setSeconds(6);
    live.update(&trainer);
    EXPECT_TRUE(live.plan()->started());
    EXPECT_EQ(300, live.plan()->remaining());
}

TEST_F(MobeatzTimelineTest, ABreakOfTheConnectionStaysAGapInTheFile) {
    QList<SessionLine> lines = trainingLines(evening, 700);
    for (int second = 200; second < 500; second++)
        lines[second].setMissing();
    const Training stored = Training::read(writeTraining(folder.filePath("a.fit"), lines));
    ASSERT_EQ(700, stored.info.seconds);
    EXPECT_EQ(100, stored.power.at(199));
    for (const int second : {200, 350, 499}) {
        EXPECT_TRUE(std::isnan(stored.power.at(second))) << second;
        EXPECT_TRUE(std::isnan(stored.heart.at(second)));
        EXPECT_TRUE(std::isnan(stored.cadence.at(second)));
        EXPECT_TRUE(std::isnan(stored.resistance.at(second)));
    }
    EXPECT_EQ(100, stored.power.at(500));
    EXPECT_EQ(100, stored.info.averagePower);
    TrainingInfo info = stored.info;
    info.zoneLimits = {100, 110, 125, 140, 160};
    Training withZones = stored;
    withZones.info = info;
    EXPECT_EQ(400, withZones.zoneSeconds(2));
}

TEST_F(MobeatzTimelineTest, TheBeltGoesOnInTheGapOfTheFile) {
    QList<SessionLine> lines = trainingLines(evening, 700);
    for (int second = 200; second < 700; second++) // the training ends in it
        lines[second].setMissing(second < 500 ? 140 : 0);
    lines[350].lapTrigger = lines[550].lapTrigger = true; // the next section of a plan
    const Training stored = Training::read(writeTraining(folder.filePath("a.fit"), lines));
    ASSERT_EQ(700, stored.info.seconds);
    EXPECT_EQ(100, stored.info.averagePower);
    EXPECT_EQ(140, stored.heart.at(350));
    EXPECT_TRUE(std::isnan(stored.heart.at(550)));
    for (const int second : {200, 350, 499, 550, 699}) {
        EXPECT_TRUE(std::isnan(stored.power.at(second))) << second;
        EXPECT_TRUE(std::isnan(stored.cadence.at(second)));
        EXPECT_TRUE(std::isnan(stored.speed.at(second)));
        EXPECT_TRUE(std::isnan(stored.resistance.at(second)));
    }
}

TEST_F(MobeatzTimelineTest, AGapThatBecomesAPauseIsTakenBack) {
    LiveState live;
    StaticTrainer trainer(100, 120, 60, 6);
    for (int second = 1; second <= 100; second++) {
        trainer.setSeconds(second);
        live.update(&trainer);
    }
    ASSERT_TRUE(live.targetTime()->choose(60));
    trainer.setHeart(170);
    trainer.online = false;
    for (int second = 101; second <= 400; second++) {
        trainer.setSeconds(second);
        live.update(&trainer);
    }
    const int zone = live.zoneOf(170), before = live.zoneOf(120);
    ASSERT_NE(zone, before);
    EXPECT_EQ(400, live.seconds());
    EXPECT_EQ(400, live.targetTime()->elapsed());
    EXPECT_NEAR(300, live.zoneSeconds(zone), 1);

    live.goBackTo(100);
    trainer.setSeconds(100);
    trainer.setPaused(true);
    live.update(&trainer);
    EXPECT_TRUE(live.paused());
    EXPECT_EQ(100, live.seconds());
    EXPECT_EQ(100, live.targetTime()->elapsed());
    EXPECT_NEAR(0, live.zoneSeconds(zone), 1);
    EXPECT_NEAR(100, live.zoneSeconds(before), 1);
    EXPECT_EQ(120, live.highest(QStringLiteral("heart")));
    EXPECT_LE(live.series(QStringLiteral("power"), 0, 1000, 2000).size(), 101);

    trainer.online = true;
    trainer.setPaused(false);
    trainer.setSeconds(101);
    live.update(&trainer);
    EXPECT_EQ(101, live.seconds());
    EXPECT_EQ(101, live.targetTime()->elapsed());
    EXPECT_EQ(60, live.targetTime()->minutes());
    EXPECT_TRUE(live.interrupted(90, 101));
}

// The clock of the driver goes on, but neither distance nor energy or work of the time without a trainer
TEST_F(MobeatzTimelineTest, TheDriverCountsNothingButTheTimeWithoutAConnection) {
    using Access = TreadmillHeartRateTestAccess;
    settings.qsettings.setValue(QZSettings::weight, 75);
    settings.qsettings.sync();
    RecordingElliptical trainer;
    Access::selectMatrix(trainer);
    Access::connectWithoutBluetooth(trainer);
    // 8 km/h, 120 steps, level 12, 150 W
    const QByteArray packet = QByteArray::fromHex("880100" "2003" "7800" "7800" "0c00" "9600" "0000");
    qint64 now = 1800000000000;
    const auto second = [&](bool sends) {
        DriverDateTime::setReplayTime(now += 1000);
        if (sends)
            Access::feed(trainer, packet);
        Access::update(trainer);
    };
    for (int i = 0; i < 11; i++)
        second(true);
    const double distance = trainer.odometer(), energy = trainer.calories().value(), work = trainer.jouls().value();
    const int seconds = QTime(0, 0).secsTo(trainer.elapsedTime());
    Access::breakConnection(trainer);
    for (int i = 0; i < 300; i++)
        second(false);
    EXPECT_NEAR(seconds + 300, QTime(0, 0).secsTo(trainer.elapsedTime()), 1);
    Access::restoreConnection(trainer);
    second(true);
    EXPECT_NEAR(distance, trainer.odometer(), 0.01);
    EXPECT_NEAR(energy, trainer.calories().value(), 1);
    EXPECT_NEAR(work, trainer.jouls().value(), 400);
    DriverDateTime::setReplayTime(0);
}

} // namespace
