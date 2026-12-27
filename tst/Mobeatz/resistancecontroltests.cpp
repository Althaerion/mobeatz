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
    bool takesLevels = true;
    bool canSetResistance() override { return takesLevels; }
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

TEST_F(MobeatzResistanceControlTest, WaitsLongerWhileTheTrainerComesNearerButNotWhenItStops) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    for (int level = 7; level <= 11; level++)
        report(level, 3);
    EXPECT_EQ(Control::Waiting, control.state()) << "15 seconds";
    report(11, 6);
    EXPECT_EQ(Control::Intervened, control.state());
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

// Minus and plus of the app
TEST_F(MobeatzResistanceControlTest, TheHandNeedsNoPermissionAndTakesItFromAnother) {
    EXPECT_TRUE(control.setByHand(7));
    EXPECT_EQ(Control::Hand, control.owner());
    EXPECT_EQ(QList<int>{7}, trainer.asked);

    control.allow(Control::HeartRate);
    control.request(Control::HeartRate, 9);
    EXPECT_TRUE(control.setByHand(5));
    EXPECT_EQ(Control::Hand, control.owner());
    EXPECT_EQ(Control::HeartRate, control.interrupted());
    EXPECT_FALSE(control.request(Control::HeartRate, 9));
    control.resume(Control::HeartRate);
    EXPECT_EQ(Control::Hand, control.owner()) << "a regulation comes back only with allow()";
    EXPECT_EQ((QList<int>{7, 9, 5}), trainer.asked);
}

TEST_F(MobeatzResistanceControlTest, TheHandHasTheLastWordAlsoAfterAnIntervention) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    report(14, 15);
    report(12, 3);
    ASSERT_EQ(Control::Intervened, control.state());
    EXPECT_TRUE(control.setByHand(13));
    report(13, 12);
    EXPECT_EQ(Control::Following, control.state());
    report(10, 3); // at the trainer again
    EXPECT_TRUE(control.setByHand(11));
    EXPECT_EQ((QList<int>{14, 13, 11}), trainer.asked);
}

// As after an intervention at the trainer
TEST_F(MobeatzResistanceControlTest, APlanGoesOnWithItsNextSectionAfterTheHand) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    control.setByHand(10);
    EXPECT_TRUE(control.returns());
    control.programSection();
    EXPECT_EQ(Control::Plan, control.owner());
    EXPECT_FALSE(control.returns());
    EXPECT_TRUE(control.request(Control::Plan, 16));
}

TEST_F(MobeatzResistanceControlTest, AfterALostConnectionThePlanDoesNotComeBackByItself) {
    control.allow(Control::Plan);
    control.request(Control::Plan, 14);
    control.setByHand(10);
    trainer.online = false;
    report(10, 1);
    EXPECT_EQ(Control::Plan, control.interrupted());
    EXPECT_FALSE(control.setByHand(9));
    trainer.online = true;
    report(10, 1);
    EXPECT_TRUE(control.setByHand(9));
    EXPECT_FALSE(control.returns());
    control.programSection();
    EXPECT_EQ(Control::Hand, control.owner());
}

TEST_F(MobeatzResistanceControlTest, OnlyTheOneWhoHasOrHadThePermissionGivesItUp) {
    control.allow(Control::Plan);
    control.setByHand(10);
    control.release(Control::Plan);
    EXPECT_EQ(Control::Hand, control.owner());
    EXPECT_EQ(Control::Nobody, control.interrupted());
    EXPECT_EQ(10, control.level());
    control.release(Control::Plan);
    EXPECT_EQ(Control::Hand, control.owner());
    control.release(Control::Hand);
    EXPECT_EQ(Control::Nobody, control.owner());
}

TEST_F(MobeatzResistanceControlTest, NobodyGoesAboveTheHighestLevelOfThePerson) {
    EXPECT_EQ(30, control.highest());
    control.setMaximumLevel(12);
    EXPECT_EQ(12, control.highest());
    control.setByHand(20);
    for (Control::Owner owner : {Control::Plan, Control::HeartRate}) {
        control.allow(owner);
        control.request(owner, 13);
    }
    control.allow(Control::Plan);
    control.programResistance(25);
    EXPECT_EQ((QList<int>{12, 12, 12, 12}), trainer.asked);
    control.programPower(200); // 20 in the driver, which sends the last level it was asked for
    EXPECT_EQ(12, trainer.asked.constLast());
    EXPECT_EQ(12, control.level());
    EXPECT_EQ(12, Control().maximumLevel()) << "stored";
    control.setMaximumLevel(99);
    EXPECT_EQ(30, control.highest());
    control.setMaximumLevel(0);
    EXPECT_EQ(1, control.highest());
}

// For the next step of the hand: several taps come before the trainer has reported anything
TEST_F(MobeatzResistanceControlTest, ExpectsTheLevelThatIsOnItsWay) {
    EXPECT_EQ(6, control.expected());
    control.setByHand(control.expected() + 1);
    control.setByHand(control.expected() + 1);
    EXPECT_EQ(8, control.expected());
    report(6, 13);
    ASSERT_EQ(Control::NoAnswer, control.state());
    EXPECT_EQ(6, control.expected()) << "the trainer did not take it";
}

// A driver sends no level that the trainer still reports. Plus and at once minus: the trainer would stay on the higher one
TEST_F(MobeatzResistanceControlTest, TakesALevelBackBeforeTheTrainerHasReportedIt) {
    control.setByHand(7);
    report(6, 1);
    control.setByHand(6);
    trainer.asked.clear();
    report(6, 1);
    EXPECT_TRUE(trainer.asked.isEmpty());
    report(7, 2);
    EXPECT_EQ(QList<int>{6}, trainer.asked) << "once";
    report(6, 15);
    EXPECT_EQ(QList<int>{6}, trainer.asked);
    EXPECT_EQ(Control::Following, control.state());
    EXPECT_EQ(0, interventions.count());
}

// ---- The app says the level, the person sets it (Halbautomatik)

/** The regulation by the power has the permission, the trainer is on level 6 and takes none. */
class MobeatzGuidanceTest : public MobeatzResistanceControlTest {
  protected:
    void begin() {
        trainer.takesLevels = false;
        report(6, 1);
        control.allow(Control::Power);
        ASSERT_TRUE(control.request(Control::Power, 6));
    }
};

TEST_F(MobeatzGuidanceTest, ATrainerThatTakesNoLevelsGetsNoneButTheyAreWanted) {
    EXPECT_FALSE(control.guides());
    begin();
    EXPECT_TRUE(control.guides());
    EXPECT_TRUE(control.guiding());
    EXPECT_TRUE(control.request(Control::Power, 9));
    EXPECT_EQ(9, control.wanted());
    EXPECT_EQ(6, control.level()) << "it is still there";
    report(6, 60); // the person takes a while
    EXPECT_EQ(Control::Following, control.state());
    EXPECT_EQ(9, control.wanted());
    control.allow(Control::Nobody);
    EXPECT_FALSE(control.guiding());
    EXPECT_EQ(0, control.wanted());
    EXPECT_TRUE(trainer.asked.isEmpty());
}

TEST_F(MobeatzGuidanceTest, LevelsOnTheWayAreNoInterventionAndDoNotCountYet) {
    begin();
    control.request(Control::Power, 14);
    for (const int level : {7, 8, 11, 13}) {
        report(level, 3);
        EXPECT_EQ(Control::Waiting, control.state()) << level;
        EXPECT_EQ(6, control.level()) << level;
        EXPECT_EQ(14, control.wanted()) << level;
    }
    report(14, 1);
    EXPECT_EQ(Control::Following, control.state()) << "at once";
    EXPECT_EQ(14, control.level());
    EXPECT_EQ(0, interventions.count());
}

TEST_F(MobeatzGuidanceTest, AnotherLevelThanTheWantedOneIsTakenOver) {
    begin();
    control.request(Control::Power, 9);
    report(8, 6);
    EXPECT_EQ(Control::Following, control.state());
    EXPECT_EQ(8, control.level());
    EXPECT_EQ(9, control.wanted()) << "perhaps on its way";
    report(12, 6);
    EXPECT_EQ(12, control.level());
    EXPECT_EQ(12, control.wanted()) << "farther than wanted: the regulation thinks again";
    control.request(Control::Power, 10);
    report(13, 6);
    EXPECT_EQ(13, control.wanted()) << "the other way";
    EXPECT_EQ(Control::Power, control.owner());
    EXPECT_EQ(0, interventions.count());
    EXPECT_TRUE(trainer.asked.isEmpty());
}

TEST_F(MobeatzGuidanceTest, NothingAboveTheHighestLevelIsWanted) {
    control.setMaximumLevel(12);
    begin();
    control.request(Control::Power, 20);
    EXPECT_EQ(12, control.wanted());
    EXPECT_EQ(12, control.highest());
}

TEST_F(MobeatzGuidanceTest, OnlyRegulationsGuide) {
    begin();
    for (const Control::Owner owner : {Control::Plan, Control::Hand}) {
        control.allow(owner);
        EXPECT_FALSE(control.guiding());
        EXPECT_FALSE(control.request(owner, 9));
    }
    EXPECT_FALSE(control.setByHand(9));
}

TEST_F(MobeatzGuidanceTest, ATrainerThatTakesLevelsGetsThemUnlessThePersonWantsToHearThem) {
    control.setGuides(true);
    control.allow(Control::HeartRate);
    control.request(Control::HeartRate, 9);
    report(6, 30);
    EXPECT_TRUE(trainer.asked.isEmpty());
    EXPECT_EQ(9, control.wanted());
    control.setGuides(false);
    EXPECT_TRUE(control.guiding()) << "from the next start on";
    control.allow(Control::Nobody);
    control.allow(Control::HeartRate);
    EXPECT_FALSE(control.guiding());
    control.request(Control::HeartRate, 9);
    EXPECT_EQ(QList<int>{9}, trainer.asked);
    EXPECT_EQ(0, control.wanted());
}

TEST_F(MobeatzGuidanceTest, ALostConnectionEndsIt) {
    begin();
    trainer.online = false;
    report(6, 1);
    EXPECT_FALSE(control.guiding());
    EXPECT_EQ(Control::Power, control.interrupted());
    EXPECT_FALSE(control.regulable());
}

} // namespace
