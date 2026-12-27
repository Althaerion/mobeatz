#include "Tools/testsettings.h"
#include "bodydata.h"
#include "plantraining.h"
#include "statictrainer.h"
#include "trainingfiles.h"
#include "traininghandover.h"

#include <QSignalSpy>
#include <cmath>
#include <gtest/gtest.h>

namespace {

const QDateTime begin(QDate(2026, 12, 21), QTime(18, 30));

/** What the app shows after Fortsetzen: file, trainer and live state go on where they were. */
class MobeatzResumeLiveTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzResumeLive")};
    QTemporaryDir folder;
    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
    }
    QString file(const QList<SessionLine> &lines) { return writeTraining(folder.filePath("a.fit"), lines); }
};

TEST_F(MobeatzResumeLiveTest, TheLinesOfAFileMakeTheSameFileAgain) {
    QList<SessionLine> lines = trainingLines(begin, 300, [](int i) {
        return TrainingSecond{100. + i, 100. + i / 3, i < 200 ? 60. : 0, i < 100 ? 6. : 12.};
    });
    for (int i = 50; i < 80; i++) // a Verbindungslücke, with a pulse in its first half
        lines[i].setMissing(i < 65 ? 130 : 0);
    const Training before = Training::read(file(lines));
    const QList<SessionLine> again = Training::lines(folder.filePath("a.fit"));
    ASSERT_EQ(300, again.size());
    EXPECT_EQ(299, int(again.last().elapsedTime));
    qfit::save(folder.filePath("b.fit"), again, ELLIPTICAL);
    const Training after = Training::read(folder.filePath("b.fit"));

    EXPECT_EQ(before.info.id, after.info.id);
    ASSERT_EQ(before.info.seconds, after.info.seconds);
    const QVector<double> Training::*const courses[] = {&Training::power, &Training::heart, &Training::cadence,
                                                        &Training::resistance, &Training::speed};
    for (const auto course : courses)
        for (int i = 0; i < 300; i++) {
            const double one = (before.*course).at(i), other = (after.*course).at(i);
            EXPECT_TRUE(std::isnan(one) == std::isnan(other) && (std::isnan(one) || qAbs(one - other) < 0.01))
                << i << ": " << one << " and " << other;
        }
    EXPECT_NEAR(before.distance, after.distance, 0.001);
    EXPECT_NEAR(before.calories, after.calories, 1);
}

TEST_F(MobeatzResumeLiveTest, ABrokenFileHasNoLines) {
    const QString name = file(trainingLines(begin, 300));
    QFile(name).resize(2000);
    EXPECT_EQ(0, Training::lines(name).size());
    EXPECT_EQ(0, Training::lines(folder.filePath("missing.fit")).size());
}

TEST_F(MobeatzResumeLiveTest, TheTrainerHasTheTotalsAndCountsOn) {
    const QList<SessionLine> lines = Training::lines(file(trainingLines(begin, 600, [](int i) {
        return TrainingSecond{i == 100 ? 300. : 100., 120, 60, 6};
    })));
    StaticTrainer trainer(200, 150, 90, 9);
    trainer.setSeconds(7); // moved before the answer
    TrainingHandover::resume(trainer, lines, {{0, Evaluation::Automatic}});
    EXPECT_EQ(599, QTime(0, 0).secsTo(trainer.elapsedTime()));
    EXPECT_NEAR(599 * 8 / 3600., trainer.currentDistance().value(), 0.002);
    EXPECT_NEAR(599 * 8 / 3600., trainer.currentDistance1s().value(), 0.002);
    EXPECT_NEAR(599 * 0.15, trainer.calories().value(), 1);
    EXPECT_NEAR(60.2, trainer.jouls().value() / 1000, 0.1);
    EXPECT_EQ(300, trainer.wattsMetric().max());
    EXPECT_TRUE(TrainingHandover::begun(trainer));
    EXPECT_TRUE(TrainingHandover::valuesMissing(trainer)) << "what it showed before says nothing any more";
    trainer.setMotion(8, 60);
    EXPECT_FALSE(TrainingHandover::valuesMissing(trainer));
}

TEST_F(MobeatzResumeLiveTest, TheLiveStateGoesOnWithTheCourseOfBefore) {
    settings.qsettings.setValue(HeartZones::maximumKey, 200);
    settings.qsettings.sync();
    Training training = Training::read(file(trainingLines(begin, 600, [](int i) {
        return TrainingSecond{100, i < 400 ? 125. : 165., 60, 6};
    })));
    training.info.pauses = {{200, 30}};
    StaticTrainer trainer(200, 150, 90, 9);
    LiveState live;
    for (int i = 0; i < 8; i++) {
        trainer.setSeconds(i);
        live.update(&trainer);
    }
    TrainingHandover::resume(trainer, Training::lines(folder.filePath("a.fit")), {{0, Evaluation::Automatic}});
    trainer.setPaused(true);
    live.resume(training, &trainer);
    live.update(&trainer);

    EXPECT_EQ(599, live.seconds());
    EXPECT_TRUE(live.begun());
    EXPECT_EQ(400, live.zoneSeconds(2));
    EXPECT_EQ(200, live.zoneSeconds(4));
    EXPECT_EQ(600, live.history().seconds());
    EXPECT_EQ(165, live.series("heart", 500, 500, 1).at(0).toPointF().y());
    EXPECT_TRUE(live.interrupted(199, 201));
    EXPECT_FALSE(live.interrupted(300, 400));
    EXPECT_EQ("9:59", live.metric("elapsed")->text().toStdString());

    trainer.setPaused(false);
    trainer.setMotion(8, 60);
    for (int i = 600; i < 1200; i++) {
        trainer.setSeconds(i);
        for (int packet = 0; packet < 4; packet++) // more often than once a second
            trainer.setMotion(8, 60);
        live.update(&trainer);
    }
    EXPECT_EQ(1199, live.seconds());
    EXPECT_EQ(1200, live.history().seconds());
    EXPECT_TRUE(live.interrupted(598, 601)) << "the time between is a pause";
    EXPECT_EQ("150", live.metric("averagePower")->text().toStdString()) << "every second counts the same";
    EXPECT_EQ("200", live.metric("maximumPower")->text().toStdString());

    // The next one is no resumed one
    trainer.clearStats();
    trainer.setSeconds(0);
    live.update(&trainer);
    EXPECT_EQ(0, live.seconds());
    EXPECT_EQ(0, live.zoneSeconds(2));
}

TEST_F(MobeatzResumeLiveTest, TheTargetTimeGoesOnWithoutRepeatingItsSentences) {
    StaticTrainer trainer(200, 150, 90, 9);
    LiveState live;
    TargetTime &target = *live.targetTime();
    QSignalSpy half(&target, &TargetTime::half), reached(&target, &TargetTime::reached);
    const Training training = Training::read(file(trainingLines(begin, 600)));
    TrainingHandover::resume(trainer, Training::lines(folder.filePath("a.fit")), {{0, Evaluation::Automatic}});
    live.resume(training, &trainer);
    target.resume(15, live.seconds());
    EXPECT_EQ(15, target.minutes());
    EXPECT_EQ(301, target.remaining());
    for (int i = 600; i <= 900; i++) {
        trainer.setMotion(8, 60);
        trainer.setSeconds(i);
        live.update(&trainer);
    }
    EXPECT_EQ(0, half.size());
    EXPECT_EQ(1, reached.size());
}

using MobeatzResumePlanTest = PlanTraining;

TEST_F(MobeatzResumePlanTest, ThePlanGoesOnInTheMiddleOfItsSectionWithoutThePermission) {
    ASSERT_TRUE(load({{2, {section(60, PlanSection::Resistance, 8), section(30, PlanSection::Zone, 2)}}}));
    control.allow(ResistanceControl::Plan);
    begin();
    run(20);
    plan.skip(); // a program that has skipped is ahead of the training
    run(40);
    ASSERT_EQ(2, plan.index());
    const int remaining = plan.remaining(), total = plan.totalRemaining(), second = live.seconds();
    const QJsonObject noted = plan.toJson();

    // The training is stopped and goes on in another run of the app
    program->clearRows();
    trainer->setPaused(true);
    run(1);
    ASSERT_FALSE(plan.active());
    live.clear();
    control.allow(ResistanceControl::Nobody);
    trainer->setPaused(false);
    QTemporaryDir folder;
    const QString file = writeTraining(folder.filePath("a.fit"), trainingLines(::begin, second + 1));
    TrainingHandover::resume(*trainer, Training::lines(file), {{0, Evaluation::Automatic}});
    live.resume(Training::read(file), trainer);
    plan.resume(noted, live.seconds());
    EXPECT_TRUE(plan.started());
    EXPECT_EQ("test", plan.trainingId().toStdString());
    EXPECT_EQ(2, plan.index());
    EXPECT_NEAR(remaining, plan.remaining(), 1);
    EXPECT_NEAR(total, plan.totalRemaining(), 1);
    EXPECT_EQ("Stufe 8", plan.target().toStdString());

    sent.clear();
    run(10);
    EXPECT_NEAR(remaining - 10, plan.remaining(), 1);
    EXPECT_EQ(ResistanceControl::Nobody, control.owner());
    EXPECT_EQ(QList<int>(), levels());
    control.allow(ResistanceControl::Plan);
    EXPECT_EQ(QList<int>({8}), levels());
    run(200);
    EXPECT_TRUE(plan.finished());
}

TEST_F(MobeatzResumePlanTest, APlanThatWasOverOnlyLeavesItsName) {
    ASSERT_TRUE(load({{1, {section(20, PlanSection::Zone, 2)}}}));
    begin();
    run(40);
    ASSERT_TRUE(plan.finished());
    const QJsonObject noted = plan.toJson();
    live.clear();
    ASSERT_EQ(QString(), plan.trainingId());
    plan.resume(noted, 40);
    EXPECT_FALSE(plan.active());
    EXPECT_EQ("test", plan.trainingId().toStdString());
    EXPECT_EQ("Test", plan.trainingName().toStdString());
    plan.resume(QJsonObject(), 40); // had none
    EXPECT_EQ(QString(), plan.trainingId());
}

// The place in the plan is written with every change: a count that is a second off now and then is none
TEST_F(MobeatzResumePlanTest, TheNoteOnlyChangesWhenThePlanMovesOnItsOwn) {
    ASSERT_TRUE(load({{1, {section(60, PlanSection::Zone, 2), section(60, PlanSection::Zone, 3)}}}));
    EXPECT_TRUE(plan.toJson().isEmpty()) << "not begun";
    begin();
    run(5);
    const QJsonObject noted = plan.toJson();
    EXPECT_FALSE(noted.isEmpty());
    run(30);
    EXPECT_EQ(noted, plan.toJson());
    plan.skip();
    run(1);
    EXPECT_NE(noted, plan.toJson());
}

} // namespace
