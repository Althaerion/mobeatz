#include "plantraining.h"
#include "statictrainer.h"

#include <memory>

namespace {

/** The chosen duration of a training without a plan (Zielzeit). */
class MobeatzTargetTimeTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTargetTime")};
    LiveState live;
    TargetTime &target = *live.targetTime();
    std::unique_ptr<StaticTrainer> trainer;
    int clock = 0;
    QStringList marks; // with the second they came

    MobeatzTargetTimeTest() {
        settings.qsettings.clear();
        settings.activate();
        connectTrainer();
        const auto note = [this](const char *mark) { marks.append(QStringLiteral("%1 %2").arg(QLatin1String(mark)).arg(target.elapsed())); };
        QObject::connect(&target, &TargetTime::half, [note] { note("half"); });
        QObject::connect(&target, &TargetTime::fiveMinutesLeft, [note] { note("five"); });
        QObject::connect(&target, &TargetTime::reached, [note] { note("reached"); });
    }
    /** A driver that counts from 0. */
    void connectTrainer() {
        trainer = std::make_unique<StaticTrainer>(150, 120, 60, 7);
        clock = 0;
        live.update(trainer.get());
    }
    void train(int seconds) {
        for (int i = 0; i < seconds; i++) {
            trainer->setSeconds(++clock);
            live.update(trainer.get());
        }
    }
    /** As homeform::Start_inner() after a training: the same driver begins again. */
    void startAgain() {
        trainer->setPaused(false);
        trainer->setSeconds(clock = 0);
        live.update(trainer.get());
    }
};

TEST_F(MobeatzTargetTimeTest, ShowsTheProgressOfTheTimeChosenBeforeTheStart) {
    EXPECT_TRUE(target.offered());
    ASSERT_TRUE(target.choose(20));
    EXPECT_EQ(1200, target.remaining());
    train(300);
    EXPECT_EQ(20, target.minutes());
    EXPECT_EQ(900, target.remaining());
    EXPECT_DOUBLE_EQ(0.25, target.progress());
}

TEST_F(MobeatzTargetTimeTest, IsChosenChangedAndRemovedInTheTraining) {
    train(600);
    EXPECT_FALSE(target.choose(5)) << "already over";
    EXPECT_FALSE(target.choose(10)) << "over in this second";
    EXPECT_FALSE(target.choose(0));
    EXPECT_FALSE(target.choose(601));
    EXPECT_EQ(0, target.minutes());
    ASSERT_TRUE(target.choose(15));
    EXPECT_EQ(300, target.remaining());
    ASSERT_TRUE(target.choose(30));
    EXPECT_FALSE(target.choose(5));
    EXPECT_EQ(30, target.minutes()) << "the one before stays";
    target.remove();
    EXPECT_EQ(0, target.minutes());
    EXPECT_EQ(0, target.remaining());
    EXPECT_DOUBLE_EQ(0, target.progress());
    train(1500);
    EXPECT_EQ(QStringList(), marks);
}

TEST_F(MobeatzTargetTimeTest, TheTrainingGoesOnAfterIt) {
    target.choose(15);
    train(1000);
    EXPECT_EQ(0, target.remaining());
    EXPECT_DOUBLE_EQ(1, target.progress());
    EXPECT_EQ(15, target.minutes());
    EXPECT_TRUE(live.running());
    EXPECT_EQ(1000, live.seconds());
}

TEST_F(MobeatzTargetTimeTest, APauseDoesNotCount) {
    target.choose(15);
    train(100);
    trainer->setPaused(true);
    for (int i = 0; i < 500; i++)
        live.update(trainer.get());
    EXPECT_EQ(800, target.remaining());
    trainer->setPaused(false);
    train(100);
    EXPECT_EQ(700, target.remaining());
}

TEST_F(MobeatzTargetTimeTest, GoesOnAfterALostConnection) {
    target.choose(20);
    train(700);
    trainer->online = false;
    live.update(trainer.get());
    connectTrainer();
    train(100);
    EXPECT_EQ(100, live.seconds());
    EXPECT_EQ(400, target.remaining());
    EXPECT_FALSE(target.choose(13)) << "800 seconds are over";
    train(500);
    EXPECT_EQ((QStringList{"half 600", "five 900", "reached 1200"}), marks);
}

TEST_F(MobeatzTargetTimeTest, TheNextTrainingOnlyGetsItSuggested) {
    EXPECT_EQ(0, target.suggestion()) << "none was chosen yet";
    target.choose(45);
    train(100);
    target.trainingFinished();
    trainer->setPaused(true);
    live.update(trainer.get());
    EXPECT_EQ(0, target.minutes());
    startAgain();
    train(10);
    EXPECT_EQ(0, target.minutes());
    EXPECT_EQ(45, target.suggestion());
    EXPECT_EQ(45, LiveState().targetTime()->suggestion()) << "after a start of the app";
}

TEST_F(MobeatzTargetTimeTest, ChosenAfterATrainingItIsForTheNextOne) {
    train(1800);
    target.trainingFinished();
    trainer->setPaused(true);
    trainer->setSeconds(1801); // the last second of the clock
    live.update(trainer.get());
    ASSERT_TRUE(target.choose(15));
    startAgain();
    train(300);
    EXPECT_EQ(600, target.remaining());
    EXPECT_EQ(QStringList(), marks);
}

// QZ may begin a training without the end of the one before
TEST_F(MobeatzTargetTimeTest, EndsWithTheTrainingAlsoWhenNobodyHasStoredIt) {
    target.choose(15);
    train(100);
    startAgain();
    EXPECT_EQ(0, target.minutes());
}

// ---- The marks for the announcements

TEST_F(MobeatzTargetTimeTest, TellsTheHalfTheLastFiveMinutesAndTheEndOnce) {
    target.choose(30);
    train(2400);
    EXPECT_EQ((QStringList{"half 900", "five 1500", "reached 1800"}), marks);
}

TEST_F(MobeatzTargetTimeTest, AShortOneHasNoLastFiveMinutes) {
    target.choose(14);
    train(1000);
    EXPECT_EQ((QStringList{"half 420", "reached 840"}), marks);
    marks.clear();
    target.trainingFinished();
    startAgain();
    target.choose(15);
    train(1000);
    EXPECT_EQ((QStringList{"half 450", "five 600", "reached 900"}), marks) << "each training has its own";
}

TEST_F(MobeatzTargetTimeTest, AChangeDoesNotMakeUpForWhatIsOver) {
    train(1000);
    target.choose(30); // the half was at 900
    train(100);
    EXPECT_EQ(QStringList(), marks);
    target.choose(20); // five minutes left were at 900
    train(100);
    EXPECT_EQ((QStringList{"reached 1200"}), marks);
}

TEST_F(MobeatzTargetTimeTest, ALongerOneHasMarksOfItsOwn) {
    target.choose(20);
    train(1250);
    marks.clear();
    target.choose(30); // half and five minutes left: 900 and 1500
    train(1000);
    EXPECT_EQ((QStringList{"five 1500", "reached 1800"}), marks);
    marks.clear();
    target.choose(30); // not again by the same one
    train(100);
    EXPECT_EQ(QStringList(), marks);
}

TEST_F(MobeatzTargetTimeTest, GoesOnInAGapOfTheConnection) {
    target.choose(20);
    train(590);
    trainer->online = false;
    train(100);
    EXPECT_EQ(690, target.elapsed());
    EXPECT_EQ(QStringList{"half 600"}, marks);
}

// The phone has slept, the app sees the time afterwards
TEST_F(MobeatzTargetTimeTest, AfterAStopOfTheAppOnlyWhatIsStillTrueIsTold) {
    const auto gap = [&](int seconds) {
        trainer->setSeconds(clock += seconds);
        live.update(trainer.get());
    };
    target.choose(20);
    train(590);
    gap(30);
    EXPECT_EQ(QStringList(), marks);
    EXPECT_EQ(620, target.elapsed());
    train(275);
    gap(8); // from 895 to 903
    EXPECT_EQ(QStringList{"five 903"}, marks);
    train(200);
    gap(200);
    EXPECT_EQ((QStringList{"five 903", "reached 1303"}), marks) << "that stays true";
}

// ---- With a plan

using MobeatzTargetTimePlanTest = PlanTraining;

TEST_F(MobeatzTargetTimePlanTest, APlanEndsItAndTakesNone) {
    TargetTime &target = *live.targetTime();
    trainer->setPaused(false);
    trainer->advance(100);
    live.update(trainer);
    ASSERT_TRUE(target.choose(30));
    ASSERT_TRUE(load({{1, {section(60, PlanSection::Zone, 2)}}}));
    EXPECT_EQ(0, target.minutes());
    EXPECT_FALSE(target.offered());
    EXPECT_FALSE(target.choose(30));
    begin();
    run(70);
    ASSERT_TRUE(plan.finished());
    EXPECT_FALSE(target.offered()) << "the training had a plan";
    target.trainingFinished();
    EXPECT_TRUE(target.offered()) << "for the next one";
}

TEST_F(MobeatzTargetTimePlanTest, IsOfferedAgainWithoutTheAbortedPlan) {
    load({{1, {section(60, PlanSection::Zone, 2)}}});
    begin();
    run(20);
    plan.abort();
    EXPECT_TRUE(live.targetTime()->offered());
    EXPECT_TRUE(live.targetTime()->choose(15));
}

// Nothing of the training changes: no plan at it, no program of QZ
TEST_F(MobeatzTargetTimePlanTest, IsNoPlan) {
    trainer->setPaused(false);
    live.targetTime()->choose(1);
    for (int i = 0; i < 90; i++) {
        trainer->advance(1);
        live.update(trainer);
    }
    EXPECT_EQ(0, live.targetTime()->remaining());
    EXPECT_FALSE(plan.active());
    EXPECT_EQ(QString(), plan.trainingId());
    EXPECT_FALSE(program);
    EXPECT_TRUE(live.running());
}

} // namespace
