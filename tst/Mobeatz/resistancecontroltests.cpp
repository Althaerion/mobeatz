#include "Tools/testsettings.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "resistancecontrol.h"
#include "statictrainer.h"

#include <QSignalSpy>
#include <gtest/gtest.h>

namespace {

using Control = ResistanceControl;

/** Reports what the test says, and notes what it was asked for. */
class ReportingTrainer : public StaticTrainer {
  public:
    explicit ReportingTrainer(double level) : StaticTrainer(100, 120, 60, level) {}
    void report(double level) { Resistance.setValue(level); }
    void changeResistance(resistance_t level) override {
        asked.append(level);
        elliptical::changeResistance(level);
    }
    resistance_t maxResistance() override { return 30; }
    double targetPower() { return RequestedPower.value(); }
    QList<int> asked;
};

class MobeatzResistanceControlTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzResistanceControl")};
    ReportingTrainer trainer{6};
    Control control;
    QSignalSpy interventions{&control, &Control::intervened};
    qint64 now = 0;

    MobeatzResistanceControlTest() {
        settings.qsettings.clear();
        settings.activate();
        control.update(&trainer, now);
    }
    /** Seconds in which the trainer reports this level. */
    void report(double level, int seconds) {
        trainer.report(level);
        for (int i = 0; i < seconds * 5; i++)
            control.update(&trainer, now += 200);
    }
};

TEST_F(MobeatzResistanceControlTest, SendsNothingWithoutPermission) {
    EXPECT_FALSE(control.request(Control::Plan, 14));
    EXPECT_TRUE(trainer.asked.isEmpty());

    control.allow(Control::Plan);
    EXPECT_TRUE(control.request(Control::Plan, 14));
    EXPECT_EQ(QList<int>{14}, trainer.asked);

    control.allow(Control::Nobody);
    EXPECT_FALSE(control.request(Control::Plan, 7));
    EXPECT_EQ(QList<int>{14}, trainer.asked);
}

TEST_F(MobeatzResistanceControlTest, HasOneOwnerAtATime) {
    control.allow(Control::Plan);
    control.allow(Control::HeartRate);
    EXPECT_FALSE(control.request(Control::Plan, 14));
    EXPECT_TRUE(control.request(Control::HeartRate, 7));
    EXPECT_EQ(QList<int>{7}, trainer.asked);
}

TEST_F(MobeatzResistanceControlTest, StaysWithinTheLevelsOfTheTrainer) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 50);
    EXPECT_EQ(30, control.level());
    control.request(Control::Plan, 0);
    EXPECT_EQ(1, control.level());
    EXPECT_EQ((QList<int>{30, 1}), trainer.asked);
}

// A gear of QZ comes on top in the driver, the target is meant as the level of the trainer
TEST_F(MobeatzResistanceControlTest, SetsTheLevelItselfWhateverTheGear) {
    trainer.setGears(2);
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    EXPECT_DOUBLE_EQ(14, trainer.lastRequestedResistance().value());
}

TEST_F(MobeatzResistanceControlTest, FollowsATrainerThatReportsLateAndInSteps) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    EXPECT_EQ(Control::Waiting, control.state());
    report(6, 4);
    report(9, 2);
    report(12, 2);
    EXPECT_EQ(Control::Waiting, control.state());
    report(14, 60);
    EXPECT_EQ(Control::Following, control.state());
    EXPECT_EQ(0, interventions.count());
}

// 6 is reported when 14 is still on the way: only later reports tell
TEST_F(MobeatzResistanceControlTest, TakesTheAnswerToAnOlderCommandForNoIntervention) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    report(6, 1);
    control.request(Control::Plan, 6);
    report(6, 1);
    report(14, 4);
    report(6, 30);
    EXPECT_EQ(Control::Following, control.state());
    EXPECT_EQ(0, interventions.count());
}

TEST_F(MobeatzResistanceControlTest, NoticesAButtonPressedAtTheTrainer) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    report(14, 15);
    report(13, 1);
    EXPECT_EQ(Control::Following, control.state()) << "one odd report is not enough";
    report(13, 2);
    EXPECT_EQ(Control::Intervened, control.state());
    ASSERT_EQ(1, interventions.count());
    EXPECT_EQ(13, interventions.at(0).at(0).toInt());

    EXPECT_FALSE(control.request(Control::Plan, 14));
    EXPECT_EQ(QList<int>{14}, trainer.asked);
    control.resume(Control::Plan);
    EXPECT_TRUE(control.request(Control::Plan, 7));
    EXPECT_EQ((QList<int>{14, 7}), trainer.asked);
}

TEST_F(MobeatzResistanceControlTest, NoticesAButtonWhileTheTrainerIsStillOnItsWay) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    report(16, 3); // no level between 6 and 14
    EXPECT_EQ(Control::Intervened, control.state());

    control.resume(Control::Plan);
    control.request(Control::Plan, 10);
    report(10, 2);
    report(12, 6); // between 16 and 10: could be a late report
    EXPECT_NE(Control::Intervened, control.state());
    report(12, 5);
    EXPECT_EQ(Control::Intervened, control.state());
}

// The control by the pulse stays off until the person switches it on again
TEST_F(MobeatzResistanceControlTest, ASectionOfAPlanDoesNotResumeAnotherOwner) {
    control.allow(Control::HeartRate);
    control.request(Control::HeartRate, 14);
    report(14, 15);
    report(12, 3);
    control.programSection();
    control.resume(Control::Plan);
    EXPECT_EQ(Control::Intervened, control.state());
    control.resume(Control::HeartRate);
    EXPECT_TRUE(control.request(Control::HeartRate, 11));
}

TEST_F(MobeatzResistanceControlTest, IgnoresASingleOddReport) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    report(14, 15);
    report(3, 1);
    report(14, 5);
    report(3, 1);
    report(14, 5);
    EXPECT_EQ(Control::Following, control.state());
}

TEST_F(MobeatzResistanceControlTest, TellsThatTheTrainerDoesNotReact) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    report(6, 13);
    EXPECT_EQ(Control::NoAnswer, control.state());
    EXPECT_EQ(0, interventions.count());
    EXPECT_TRUE(control.request(Control::Plan, 7)) << "the next section tries again";
}

TEST_F(MobeatzResistanceControlTest, DoesNotClaimALevelTheTrainerNeverReports) {
    StaticTrainer silent(100, 120, 60, qQNaN());
    control.update(&silent, now);
    control.allow(Control::Plan);
    EXPECT_TRUE(control.request(Control::Plan, 14));
    control.update(&silent, now += 9000);
    EXPECT_EQ(Control::Waiting, control.state());
    control.update(&silent, now += 2000);
    EXPECT_EQ(Control::NoAnswer, control.state());
}

// As horizontreadmill runs a crosstrainer: it has no command for the resistance
TEST_F(MobeatzResistanceControlTest, RefusesATrainerWithoutControllableResistance) {
    horizontreadmill treadmill(false, false);
    control.update(&treadmill, now);
    EXPECT_FALSE(control.controllable());
    control.allow(Control::Plan);
    EXPECT_FALSE(control.request(Control::Plan, 14));
    EXPECT_EQ(Control::Idle, control.state());
}

TEST_F(MobeatzResistanceControlTest, ForgetsTheCommandWithTheConnection) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    report(14, 15);
    trainer.online = false;
    report(14, 1);
    EXPECT_FALSE(control.controllable());
    EXPECT_FALSE(control.request(Control::Plan, 7));
    trainer.online = true;
    report(1, 20);
    EXPECT_EQ(Control::Idle, control.state());
    EXPECT_EQ(0, interventions.count());

    // And the permission: only the person gives it back
    EXPECT_EQ(Control::Nobody, control.owner());
    EXPECT_EQ(Control::Plan, control.interrupted());
    const int asked = trainer.asked.size();
    EXPECT_FALSE(control.request(Control::Plan, 7));
    control.programResistance(7);
    EXPECT_EQ(asked, trainer.asked.size());
    control.allow(Control::Plan);
    EXPECT_EQ(Control::Nobody, control.interrupted());
    EXPECT_TRUE(control.request(Control::Plan, 7));

    trainer.online = false;
    report(7, 1);
    ASSERT_EQ(Control::Plan, control.interrupted());
    control.allow(Control::Nobody); // the person does not want it any more
    EXPECT_EQ(Control::Nobody, control.interrupted());
}

TEST_F(MobeatzResistanceControlTest, APermissionBeforeTheFirstConnectionStays) {
    Control early;
    early.allow(Control::Plan);
    early.update(nullptr, now);
    trainer.online = false;
    early.update(&trainer, now += 200);
    trainer.online = true;
    early.update(&trainer, now += 200);
    EXPECT_EQ(Control::Plan, early.owner());
}

TEST_F(MobeatzResistanceControlTest, LetsProgramsOfQzThroughOnlyWithPermission) {
    control.programPower(150);
    control.programResistance(12);
    EXPECT_TRUE(trainer.asked.isEmpty());
    EXPECT_DOUBLE_EQ(150, trainer.targetPower()) << "the target stays visible";
    EXPECT_TRUE(trainer.autoResistance());

    control.allow(Control::Plan);
    control.programResistance(12);
    EXPECT_EQ(QList<int>{12}, trainer.asked);
    report(12, 15);
    report(9, 3);
    control.programPower(150);
    EXPECT_EQ(QList<int>{12}, trainer.asked) << "the person has the last word";
    control.programSection();
    control.programPower(150); // 150 / 10, as QZ does
    EXPECT_EQ((QList<int>{12, 15}), trainer.asked);
    EXPECT_EQ(15, control.level());
}

} // namespace
