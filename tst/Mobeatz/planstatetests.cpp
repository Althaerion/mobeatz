#include "heartzoneeditor.h"
#include "plantraining.h"

namespace {

using MobeatzPlanStateTest = PlanTraining;

TEST_F(MobeatzPlanStateTest, LeadsThroughTheSectionsWithTargetRemainingTimeAndNextTarget) {
    ASSERT_TRUE(load({{1, {section(60, PlanSection::Power, 100)}},
                      {2, {section(30, PlanSection::Resistance, 9), section(20, PlanSection::Zone, 2)}}}));
    EXPECT_TRUE(plan.active());
    EXPECT_FALSE(plan.started());
    begin();
    run(1);
    EXPECT_TRUE(plan.started());
    EXPECT_EQ(QStringLiteral("1/5"), text("planSection"));
    EXPECT_EQ(QStringLiteral("100 W"), text("planTarget"));
    EXPECT_EQ(QStringLiteral("0:59"), text("planRemaining"));
    EXPECT_EQ(QStringLiteral("Stufe 9"), text("planNext"));
    EXPECT_EQ(QStringLiteral("2:39"), text("planTotalRemaining"));
    run(59);
    EXPECT_EQ(QStringLiteral("0:00"), text("planRemaining"));
    run(1);
    EXPECT_EQ(QStringLiteral("2/5"), text("planSection"));
    EXPECT_EQ(QStringLiteral("Stufe 9"), text("planTarget"));
    EXPECT_EQ(QStringLiteral("0:29"), text("planRemaining"));
    EXPECT_EQ(QStringLiteral("Zone 2"), text("planNext"));
    run(9);
    EXPECT_NEAR(1.0 / 3, plan.progress(), 0.001);
    run(80); // 150 of 160 seconds
    EXPECT_EQ(QStringLiteral("5/5"), text("planSection"));
    EXPECT_EQ(QStringLiteral("Ende"), text("planNext"));
    run(11);
    EXPECT_TRUE(plan.finished());
    EXPECT_FALSE(plan.active());
    EXPECT_EQ(QStringLiteral("–"), text("planTarget"));
    EXPECT_TRUE(live.running()) << "the training goes on";
    EXPECT_EQ(QStringLiteral("test"), plan.trainingId());
}

TEST_F(MobeatzPlanStateTest, TellsTheDeviationForEveryTarget) {
    load({{1, {section(60, PlanSection::Power, 500), section(60, PlanSection::Resistance, 4),
               section(60, PlanSection::Cadence, 200), section(60, PlanSection::Zone, 5), section(60, PlanSection::Zone, 1)}}});
    begin();
    run(50);
    EXPECT_DOUBLE_EQ(live.metric(QStringLiteral("power"))->value() - 500, live.metric(QStringLiteral("planDeviation"))->value());
    EXPECT_TRUE(text("planDeviation").startsWith(QStringLiteral("−")) && text("planDeviation").endsWith(QStringLiteral(" W")));
    run(60);
    EXPECT_EQ(QStringLiteral("+2"), text("planDeviation"));
    run(60);
    EXPECT_TRUE(text("planDeviation").endsWith(QStringLiteral(" UPM")));
    run(60);
    const double heart = live.metric(QStringLiteral("heart"))->value();
    EXPECT_DOUBLE_EQ(heart - HeartZones::current().limits()[4], live.metric(QStringLiteral("planDeviation"))->value());
}

// The limits of the person, also when they move during the section
TEST_F(MobeatzPlanStateTest, FollowsTheLimitsOfTheHeartRateZones) {
    load({{1, {section(600, PlanSection::Zone, 2)}}});
    begin();
    trainer->pressResistance(14);
    run(200);
    const int heart = qRound(live.metric(QStringLiteral("heart"))->value());
    HeartZoneEditor editor;
    editor.moveLimit(5, 999); // make room
    editor.moveLimit(4, 999);
    editor.moveLimit(3, heart - 9);
    live.update(trainer);
    EXPECT_EQ(heart - 9, HeartZones::current().limits()[2]);
    EXPECT_EQ(QStringLiteral("+10 bpm"), text("planDeviation"));
    editor.moveLimit(3, heart + 5);
    live.update(trainer);
    EXPECT_EQ(QStringLiteral("0 bpm"), text("planDeviation"));
}

TEST_F(MobeatzPlanStateTest, StandsStillInAPause) {
    load({{1, {section(60, PlanSection::Zone, 2), section(60, PlanSection::Zone, 3)}}});
    begin();
    run(20);
    trainer->setPaused(true);
    run(300);
    EXPECT_EQ(QStringLiteral("0:40"), text("planRemaining"));
    trainer->setPaused(false);
    run(10);
    EXPECT_EQ(QStringLiteral("0:30"), text("planRemaining"));
    EXPECT_EQ(QStringLiteral("1/2"), text("planSection"));
}

// A Verbindungslücke of 90 s that becomes a pause: the plan was not over when it began
TEST_F(MobeatzPlanStateTest, APlanThatEndedInALongGapComesBack) {
    ASSERT_TRUE(load({{1, {section(60, PlanSection::Zone, 2), section(60, PlanSection::Resistance, 8)}}}));
    begin();
    run(20);
    plan.skip(); // ahead of the training from now on
    run(40);
    ASSERT_EQ(1, plan.index());
    const int second = live.seconds(), remaining = plan.remaining();
    ASSERT_GT(remaining, 0);
    run(90);
    ASSERT_TRUE(plan.finished());

    trainer->setPaused(true);
    live.goBackTo(QTime(0, 0).secsTo(trainer->elapsedTime()) - 90);
    ASSERT_EQ(second, live.seconds());
    EXPECT_FALSE(plan.finished());
    EXPECT_TRUE(plan.started());
    EXPECT_EQ("test", plan.trainingId().toStdString());
    EXPECT_EQ(1, plan.index());
    EXPECT_NEAR(remaining, plan.remaining(), 1);
    EXPECT_EQ(ResistanceControl::Nobody, control.owner()) << "the person has to allow it again";
}

TEST_F(MobeatzPlanStateTest, APlanThatWasOverBeforeTheGapStaysOver) {
    ASSERT_TRUE(load({{1, {section(30, PlanSection::Zone, 2)}}}));
    begin();
    run(40);
    ASSERT_TRUE(plan.finished());
    run(90);
    trainer->setPaused(true);
    live.goBackTo(QTime(0, 0).secsTo(trainer->elapsedTime()) - 90);
    EXPECT_TRUE(plan.finished());
    EXPECT_FALSE(plan.active());
}

TEST_F(MobeatzPlanStateTest, SkipsASectionAndAborts) {
    load({{1, {section(60, PlanSection::Zone, 2), section(60, PlanSection::Zone, 3), section(60, PlanSection::Zone, 4)}}});
    begin();
    run(20);
    plan.skip();
    run(1);
    EXPECT_EQ(QStringLiteral("2/3"), text("planSection"));
    EXPECT_EQ(QStringLiteral("0:59"), text("planRemaining"));

    plan.abort();
    run(1);
    EXPECT_FALSE(plan.active());
    EXPECT_FALSE(plan.finished());
    EXPECT_EQ(QString(), plan.trainingId()) << "not comparable with trainings after this plan";
    EXPECT_EQ(QStringLiteral("–"), text("planRemaining"));
    EXPECT_TRUE(live.running());
    EXPECT_TRUE(program->rows.isEmpty());
}

TEST_F(MobeatzPlanStateTest, SkippingTheLastSectionFinishesThePlan) {
    load({{1, {section(60, PlanSection::Zone, 2)}}});
    begin();
    run(5);
    plan.skip();
    run(1);
    EXPECT_TRUE(plan.finished());
}

TEST_F(MobeatzPlanStateTest, OnlyShowsTheLevelWithoutPermission) {
    load({{1, {section(30, PlanSection::Resistance, 12), section(30, PlanSection::Resistance, 8)}}});
    begin();
    run(45);
    EXPECT_TRUE(sent.isEmpty());
    EXPECT_DOUBLE_EQ(6, trainer->currentResistance().value());
    EXPECT_EQ(QStringLiteral("Stufe 8"), text("planTarget"));
}

TEST_F(MobeatzPlanStateTest, SetsTheLevelOfEverySectionWithPermission) {
    load({{1, {section(30, PlanSection::Resistance, 12)}},
          {2, {section(30, PlanSection::Resistance, 20), section(30, PlanSection::Resistance, 8)}},
          {1, {section(30, PlanSection::Power, 150)}}});
    control.allow(ResistanceControl::Plan);
    EXPECT_TRUE(sent.isEmpty()) << "not before the training";
    begin();
    run(5);
    EXPECT_DOUBLE_EQ(12, trainer->currentResistance().value());
    run(30);
    EXPECT_DOUBLE_EQ(20, trainer->currentResistance().value());
    run(140);
    // Watts are only shown, no level belongs to them
    EXPECT_EQ((QList<int>{12, 20, 8, 20, 8}), levels());
    EXPECT_DOUBLE_EQ(8, trainer->currentResistance().value());
    EXPECT_EQ(ResistanceControl::Following, control.state());
    run(20);
    EXPECT_TRUE(plan.finished());
    EXPECT_EQ(ResistanceControl::Nobody, control.owner()) << "the permission ends with the plan";
}

TEST_F(MobeatzPlanStateTest, SetsTheLevelAtOnceWhenThePermissionComesLater) {
    load({{1, {section(60, PlanSection::Resistance, 12)}}});
    begin();
    run(10);
    control.allow(ResistanceControl::Plan);
    EXPECT_EQ(QList<int>{12}, levels());
    control.allow(ResistanceControl::Nobody);
    run(5);
    EXPECT_EQ(QList<int>{12}, levels());
}

TEST_F(MobeatzPlanStateTest, LeavesAChangeAtTheTrainerUntilTheNextSection) {
    load({{1, {section(60, PlanSection::Resistance, 12), section(60, PlanSection::Resistance, 8)}}});
    begin();
    control.allow(ResistanceControl::Plan);
    run(20);
    trainer->pressResistance(10);
    run(35);
    EXPECT_EQ(ResistanceControl::Intervened, control.state());
    EXPECT_DOUBLE_EQ(10, trainer->currentResistance().value());
    EXPECT_EQ(QList<int>{12}, levels());
    EXPECT_EQ(QStringLiteral("−2"), text("planDeviation"));
    run(20);
    EXPECT_EQ((QList<int>{12, 8}), levels());
    EXPECT_DOUBLE_EQ(8, trainer->currentResistance().value());
}

// Minus and plus of the app. The program of QZ tells of a section before the plan does
TEST_F(MobeatzPlanStateTest, LeavesALevelByHandUntilTheNextSection) {
    load({{1, {section(60, PlanSection::Resistance, 12), section(60, PlanSection::Resistance, 8)}}});
    QObject::connect(program.data(), &trainprogram::intervalTransitionApplied, &control, &ResistanceControl::programSection);
    begin();
    control.allow(ResistanceControl::Plan);
    run(20);
    control.setByHand(10);
    run(35);
    EXPECT_DOUBLE_EQ(10, trainer->currentResistance().value());
    EXPECT_EQ("Von Hand geändert", plan.resistanceText().toStdString());
    run(20);
    EXPECT_EQ((QList<int>{12, 10, 8}), levels()) << "the new level once, the old one not again";
    EXPECT_EQ(ResistanceControl::Plan, control.owner());
}

TEST_F(MobeatzPlanStateTest, GoesDownWithTheHighestLevelOfThePerson) {
    load({{1, {section(60, PlanSection::Resistance, 12)}}});
    begin();
    control.allow(ResistanceControl::Plan);
    run(20);
    control.setMaximumLevel(9);
    run(5);
    EXPECT_EQ((QList<int>{12, 9}), levels());
    EXPECT_EQ("Stufe 9", plan.target().toStdString());
}

TEST_F(MobeatzPlanStateTest, EndsWithTheTrainingAndKeepsItsNameForTheSavedOne) {
    load({{1, {section(60, PlanSection::Resistance, 12)}}}, "grundlage");
    begin();
    control.allow(ResistanceControl::Plan);
    run(20);
    program->clearRows(); // homeform::Stop()
    trainer->setPaused(true);
    run(1);
    EXPECT_FALSE(plan.active());
    EXPECT_FALSE(plan.finished());
    EXPECT_EQ(ResistanceControl::Nobody, control.owner());
    EXPECT_EQ(QStringLiteral("grundlage"), plan.trainingId());
    EXPECT_EQ(QStringLiteral("Test"), plan.trainingName());

    begin(); // the next one without a plan
    run(1);
    EXPECT_EQ(QString(), plan.trainingId());
}

TEST_F(MobeatzPlanStateTest, NeedsThePermissionAgainForAnotherPlan) {
    load({{1, {section(60, PlanSection::Resistance, 12)}}});
    control.allow(ResistanceControl::Plan);
    load({{1, {section(60, PlanSection::Resistance, 20)}}});
    begin();
    run(10);
    EXPECT_TRUE(sent.isEmpty());
}

TEST_F(MobeatzPlanStateTest, RefusesAPlanThatCannotBeTrained) {
    EXPECT_FALSE(load({}));
    EXPECT_FALSE(load({{1, {section(0, PlanSection::Zone, 1)}}}));
    EXPECT_FALSE(plan.active());
}

// QZ would regulate the speed of a treadmill by them
TEST_F(MobeatzPlanStateTest, GivesQzNoTargetsItWouldActOn) {
    load({{1, {section(60, PlanSection::Zone, 2), section(60, PlanSection::Power, 100), section(60, PlanSection::Resistance, 9)}}});
    for (const trainrow &row : program->rows) {
        EXPECT_EQ(-1, row.zoneHR);
        EXPECT_EQ(-1, row.power);
        EXPECT_EQ(-1, row.resistance);
        EXPECT_EQ(QTime(0, 1), row.duration);
    }
}

// Only what the trainer reports counts as set
// QZ hears of the first turn of the pedals only from bikes and treadmills
TEST_F(MobeatzPlanStateTest, StartsWithTheTrainingWithoutTheButton) {
    ASSERT_TRUE(load({{1, {section(60, PlanSection::Resistance, 9), section(60, PlanSection::Resistance, 5)}}}));
    control.allow(ResistanceControl::Plan);
    run(20);
    EXPECT_TRUE(plan.started());
    EXPECT_EQ(QList<int>({9}), levels());
    EXPECT_NEAR(40, plan.remaining(), 2);
}

TEST_F(MobeatzPlanStateTest, SaysWhoSetsTheLevel) {
    load({{1, {section(60, PlanSection::Resistance, 12), section(60, PlanSection::Resistance, 8), section(60, PlanSection::Zone, 2)}}});
    EXPECT_EQ(QStringLiteral("Bitte selbst einstellen"), plan.resistanceText());
    begin();
    run(5);
    EXPECT_EQ(QStringLiteral("Bitte selbst einstellen"), plan.resistanceText());
    control.allow(ResistanceControl::Plan);
    EXPECT_EQ(QStringLiteral("Wird eingestellt"), plan.resistanceText());
    run(2);
    EXPECT_EQ(QStringLiteral("Automatisch eingestellt"), plan.resistanceText());
    trainer->pressResistance(5);
    run(15);
    EXPECT_EQ(QStringLiteral("Am Trainer geändert"), plan.resistanceText());
    run(100);
    EXPECT_EQ(QStringLiteral("Zone 2"), text("planTarget"));
    EXPECT_EQ(QString(), plan.resistanceText());
}

} // namespace
