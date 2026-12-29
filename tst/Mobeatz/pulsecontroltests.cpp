#include "devices/horizontreadmill/horizontreadmill.h"
#include "driveraccess.h"
#include "pulsetraining.h"

#include <QSignalSpy>

namespace {

class MobeatzPulseControlTest : public PulseTraining {
  protected:
    /** How often the level went up, or down for the pulse, since the event with this number. */
    int raised(int from) const {
        return count(from, {PulseEvent::Raised, PulseEvent::Loaded});
    }
    int count(int from, const QList<PulseEvent::Kind> &kinds) const {
        int count = 0;
        for (const PulseEvent &event : control.events().mid(from))
            count += kinds.contains(event.kind);
        return count;
    }
};

TEST_F(MobeatzPulseControlTest, IsOffUntilThePersonSwitchesItOn) {
    run(300, 100);
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());

    EXPECT_TRUE(control.start());
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_EQ(PulseEvent::Started, last());
    run(60, 100);
    EXPECT_GT(resistance.level(), 6);
}

TEST_F(MobeatzPulseControlTest, IsOffAfterARestartAndRemembersOnlyTheNumbers) {
    control.setInterval(25);
    begin();
    PulseControl restarted;
    ResistanceControl other;
    restarted.connectTo(&other, &power);
    restarted.update(live, &trainer, 0);
    EXPECT_EQ(Control::Off, restarted.state());
    EXPECT_EQ(130, restarted.target());
    EXPECT_EQ(10, restarted.maximumLevel());
    EXPECT_EQ(25, restarted.interval());
}

TEST_F(MobeatzPulseControlTest, IsNotThereWhileTheFunctionIsOff) {
    begin();
    EXPECT_TRUE(control.offered());
    QSettings().remove(QStringLiteral("mobeatz/functions/pulseControl")); // off as preset
    run(1, 110);
    EXPECT_FALSE(control.offered());
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());
    EXPECT_FALSE(control.start());
}

TEST_F(MobeatzPulseControlTest, KeepsTheNumbersInTheirLimits) {
    settings.qsettings.clear();
    settings.qsettings.setValue(HeartZones::maximumKey, 180);
    EXPECT_EQ(30, control.interval());
    EXPECT_EQ(8, control.maximumLevel());
    const QVector<int> limits = HeartZones::current().limits();
    EXPECT_GE(control.target(), limits.at(1));
    EXPECT_LT(control.target(), limits.at(2));
    control.setInterval(5);
    EXPECT_EQ(20, control.interval());
    control.setInterval(90);
    EXPECT_EQ(30, control.interval());
    control.setTarget(20);
    EXPECT_EQ(80, control.target());
    control.setTarget(250);
    EXPECT_EQ(limits.at(4) - 1, control.target());
    control.setMaximumLevel(0);
    EXPECT_EQ(1, control.maximumLevel());
}

TEST_F(MobeatzPulseControlTest, RaisesSeveralLevelsFarFromTheTargetWithTheIntervalBetween) {
    trainer.sends = PulseTrainer::OfTheLevel;
    control.setMaximumLevel(20);
    control.setInterval(20);
    begin(100);
    int level = 6, before = 0, most = 0;
    for (int second = 1; second <= 200; second++) {
        run(1, 100);
        for (const int next : sent()) {
            EXPECT_GT(next, level);
            EXPECT_LE(next, level + PowerControl::largestGuess) << "it does not know this trainer yet";
            most = qMax(most, next - level);
            EXPECT_GE(second - before, 20);
            level = next;
            before = second;
        }
    }
    EXPECT_GE(level, 13);
    EXPECT_EQ(3, most);
}

// The trainer takes no levels: she is told the level for the target, not only the next one
TEST_F(MobeatzPulseControlTest, AsksForSeveralLevelsWhenThePersonSetsThem) {
    trainer.sends = PulseTrainer::OfTheLevel;
    trainer.takesLevels = false;
    control.setMaximumLevel(12);
    run(120, 100); // long enough to know that this pulse belongs to this power
    begin(100);
    run(35, 100);
    EXPECT_GE(resistance.wanted(), 8);
    int most = 0;
    for (int second = 0; second < 300; second++) {
        trainer.press(resistance.wanted());
        run(1, 100);
        most = qMax(most, resistance.wanted());
    }
    EXPECT_EQ(12, most);
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_FALSE(control.urgent());
    run(30, 137);
    run(30, 137);
    EXPECT_TRUE(control.urgent());
    EXPECT_LE(resistance.wanted(), 10);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseControlTest, LowersWithTheIntervalBetweenDownToTheFirst) {
    trainer.press(4);
    begin(150);
    int level = 4, before = 0;
    for (int second = 1; second <= 200; second++) {
        run(1, 150);
        for (const int next : sent()) {
            EXPECT_LT(next, level);
            EXPECT_GE(second - before, 30);
            level = next;
            before = second;
        }
    }
    EXPECT_EQ(1, level);
    EXPECT_EQ(Control::Active, control.state());
}

TEST_F(MobeatzPulseControlTest, NeverGoesAboveTheHighestLevel) {
    control.setMaximumLevel(8);
    begin(100);
    run(900, 100);
    EXPECT_EQ((QList<int>{7, 8}), sent());
    EXPECT_NE(-1, control.status().indexOf(QStringLiteral("Höchststufe")));
}

TEST_F(MobeatzPulseControlTest, NeverGoesAboveTheHighestLevelOfTheTrainer) {
    control.setMaximumLevel(50);
    trainer.press(29);
    begin(100);
    run(600, 100);
    EXPECT_EQ(QList<int>{30}, sent());
    EXPECT_EQ(PulseEvent::Raised, last());
    EXPECT_EQ(2, control.events().size());
}

TEST_F(MobeatzPulseControlTest, LeavesTheLevelAloneAtTheTarget) {
    begin(130);
    run(1200, 130);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(Control::Active, control.state());
}

TEST_F(MobeatzPulseControlTest, WaitsWhileThePulseIsOnItsWayToTheTarget) {
    begin(100);
    for (int heart = 100; heart < 124; heart++)
        run(4, heart); // 15 bpm a minute
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseControlTest, WithoutAPulseItDoesNotRaiseAfter10AndPausesAfter30Seconds) {
    begin(100);
    run(25, 100);
    run(12, 0);
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_NE(-1, control.status().indexOf(QStringLiteral("Kein Puls")));
    run(16, 0);
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_TRUE(sent().isEmpty());
    run(3, 0);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::NoPulse, last());
    run(300, 100);
    EXPECT_EQ(Control::Paused, control.state()) << "it never begins again by itself";
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_TRUE(control.start());
}

// A belt without contact, and a sensor that has no value
TEST_F(MobeatzPulseControlTest, TakesAValueNoHeartHasForNoPulse) {
    for (const double value : {255.0, 20.0}) {
        begin(100);
        run(25, 100);
        run(28, value);
        EXPECT_EQ(Control::Active, control.state());
        run(4, value);
        EXPECT_EQ(Control::Paused, control.state()) << value;
        EXPECT_EQ(PulseEvent::Implausible, last()) << value;
        EXPECT_TRUE(sent().isEmpty()) << value;
    }
    EXPECT_FALSE(control.start());
}

// The belt counts every second beat only: raising would be the worst answer
TEST_F(MobeatzPulseControlTest, DoesNotBelieveAPulseThatJumps) {
    begin(150);
    run(25, 130);
    run(28, 65);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(Control::Active, control.state());
    run(300, 65);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::Implausible, last());
}

TEST_F(MobeatzPulseControlTest, GoesOnAfterAShortDisturbance) {
    begin(130);
    run(60, 130);
    run(15, 255);
    run(200, 128);
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseControlTest, DoesNotRaiseWithAPulseThatStandsStillAndPausesAfter2Minutes) {
    begin(100);
    const auto still = [this](int seconds) {
        for (int i = 0; i < seconds; i++) {
            trainer.setHeart(100);
            run(1, 0);
        }
    };
    control.setInterval(30);
    still(115);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(Control::Active, control.state());
    still(10);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::Frozen, last());
}

// A steady person at the target may show the same number for minutes, but not for five
TEST_F(MobeatzPulseControlTest, IsMorePatientWithAStillPulseAtTheTarget) {
    begin(130);
    const auto still = [this](int seconds) {
        for (int i = 0; i < seconds; i++) {
            trainer.setHeart(130);
            run(1, 0);
        }
    };
    still(290);
    EXPECT_EQ(Control::Active, control.state());
    still(15);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::Frozen, last());
    EXPECT_TRUE(sent().isEmpty());
}

// It lowers with every interval, also while the pulse already falls, and goes on until it is below
TEST_F(MobeatzPulseControlTest, OverTheMaximumPulseItLowersWithoutWaiting) {
    trainer.sends = PulseTrainer::OfTheLevel;
    control.setMaximumLevel(25);
    trainer.press(25);
    begin(186);
    for (int heart = 190; heart > 182; heart--)
        run(12, heart); // falls 5 bpm a minute
    EXPECT_GE(count(0, {PulseEvent::Lowered, PulseEvent::Relieved}), 3);
    EXPECT_EQ(0, raised(0));
    EXPECT_LE(resistance.level(), 15);
}

// The window of the highest target must not reach over it
TEST_F(MobeatzPulseControlTest, LowersOverTheMaximumPulseAlsoWithinTheWindow) {
    settings.qsettings.setValue(HeartZones::limitsKey, QStringList{"100", "120", "140", "160", "178"});
    ASSERT_EQ(177, control.highestTarget());
    control.setTarget(177);
    control.setWindow(10);
    begin(182);
    run(35, 182);
    EXPECT_EQ(1, count(0, {PulseEvent::Lowered}));
    EXPECT_LT(resistance.level(), 6);
}

TEST_F(MobeatzPulseControlTest, AWiderWindowIsNoMorePatientWithAStillPulse) {
    control.setWindow(10);
    begin(122);
    for (int i = 0; i < 125; i++) {
        trainer.setHeart(122);
        run(1, 0);
    }
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::Frozen, last());
}

TEST_F(MobeatzPulseControlTest, PausesAtOnceWhenThePersonSetsALevelAtTheTrainer) {
    begin(100);
    trainer.press(4); // before the first change of the app
    run(3, 100);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::Intervened, last());
    EXPECT_EQ(4, control.events().constLast().level);
    run(600, 100);
    EXPECT_TRUE(sent().isEmpty());

    EXPECT_TRUE(control.start());
    sent();
    run(40, 100);
    EXPECT_EQ(1, sent().size());
    EXPECT_NEAR(6, resistance.level(), 1) << "goes on from the level of the person";
    run(12, 100);
    trainer.press(9);
    run(3, 100);
    EXPECT_EQ(PulseEvent::Intervened, last());
    run(600, 100);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseControlTest, ALateTrainerIsNoIntervention) {
    for (const int delay : {4, 9, 11}) {
        trainer.delay = delay;
        control.setInterval(20);
        begin(100);
        run(200, 100);
        EXPECT_EQ(Control::Active, control.state()) << delay;
        EXPECT_GE(resistance.level(), 8) << delay;
        control.stop();
        run(15, 100); // the last command arrives
        trainer.press(6);
        run(60, 100);
        sent();
    }
}

TEST_F(MobeatzPulseControlTest, PausesWhenTheTrainerDoesNotReportTheLevel) {
    trainer.obeys = false;
    begin(100);
    run(31, 100);
    EXPECT_EQ(QList<int>{7}, sent());
    run(25, 100);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::NoAnswer, last());
    run(300, 100);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseControlTest, ABrokenConnectionPausesItUntilThePersonGoesOn) {
    begin(100);
    trainer.online = false;
    run(1, 100);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::Disconnected, last());
    EXPECT_TRUE(control.interrupted());
    EXPECT_FALSE(control.start());
    trainer.online = true;
    run(300, 100);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(sent().isEmpty()) << "nothing goes on by itself";
    EXPECT_TRUE(control.start());
    EXPECT_FALSE(control.interrupted());
    EXPECT_EQ(Control::Active, control.state());
}

TEST_F(MobeatzPulseControlTest, AnotherTrainerPausesItToo) {
    begin(100);
    PulseTrainer other;
    other.setSeconds(5);
    tick(&other);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(control.interrupted());
    EXPECT_TRUE(other.asked.isEmpty());
}

TEST_F(MobeatzPulseControlTest, APauseOfTheTrainingPausesItAndANewTrainingEndsIt) {
    begin(100);
    trainer.setPaused(true);
    run(1, 100);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::TrainingPaused, last());
    EXPECT_FALSE(control.start());
    trainer.setPaused(false);
    run(300, 100);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(sent().isEmpty());

    EXPECT_TRUE(control.start());
    control.trainingStarted();
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());
    EXPECT_TRUE(control.events().isEmpty());
}

// The phone stopped the app in the background
TEST_F(MobeatzPulseControlTest, AfterTheAppStoodStillItWatchesFirst) {
    begin(100);
    run(29, 100);
    now += 15000;
    run(20, 100);
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_TRUE(sent().isEmpty());

    now += 40000;
    run(1, 100);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::Asleep, last());
}

TEST_F(MobeatzPulseControlTest, DoesNotRaiseWhileNobodyPedals) {
    begin(100);
    trainer.setCadence(0);
    run(300, 100);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(Control::Active, control.state());
    trainer.setCadence(60);
    run(25, 100);
    EXPECT_TRUE(sent().isEmpty()) << "the pulse has fallen meanwhile";
    run(10, 100);
    EXPECT_EQ(QList<int>{7}, sent());
}

TEST_F(MobeatzPulseControlTest, APlanAndTheControlExcludeEachOther) {
    run(2, 100);
    resistance.allow(ResistanceControl::Plan);
    EXPECT_TRUE(control.replacesPlan());
    EXPECT_TRUE(control.start());
    EXPECT_EQ(ResistanceControl::HeartRate, resistance.owner());
    EXPECT_FALSE(resistance.request(ResistanceControl::Plan, 12));
    EXPECT_EQ(Control::Active, control.state());

    resistance.allow(ResistanceControl::Plan);
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_EQ(PulseEvent::Replaced, last());
    EXPECT_EQ(ResistanceControl::Plan, resistance.owner());
    sent();
    run(300, 100);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseControlTest, StopsAtOnceAndLeavesTheLevel) {
    begin(100);
    run(31, 100);
    EXPECT_EQ(QList<int>{7}, sent());
    control.stop();
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_EQ(PulseEvent::Stopped, last());
    EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());
    run(300, 100);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(7, resistance.reported());
}

TEST_F(MobeatzPulseControlTest, SaysWhyItCannotBeSwitchedOn) {
    const auto refused = [this](const char *part) {
        EXPECT_FALSE(control.start());
        EXPECT_NE(-1, control.refusal().indexOf(QString::fromUtf8(part))) << part << ": " << qPrintable(control.refusal());
        EXPECT_NE(Control::Active, control.state());
        EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());
    };
    refused("Training");
    trainer.setHeart(0);
    run(1, 0);
    refused("Kein Puls");
    run(1, 100);
    trainer.press(11);
    run(1, 100);
    refused("Höchststufe");
    trainer.press(10);
    run(1, 100);
    EXPECT_TRUE(control.start());
    control.stop();
    trainer.setPaused(true);
    run(1, 100);
    refused("Training");
    EXPECT_TRUE(sent().size() <= 1);

    horizontreadmill treadmill(false, false); // connected() is false, so it could not be used anyway
    tick(&treadmill);
    refused("Training");

    treadmill.rawRecorder.setReplaying(); // counts as connected
    tick(&treadmill);
    refused("Laufband");
    refused("Geräteart");
}

TEST_F(MobeatzPulseControlTest, RefusesATrainerThatReportsNoLevel) {
    StaticTrainer silent(100, 100, 60, qQNaN());
    silent.setSeconds(10);
    tick(&silent);
    EXPECT_FALSE(control.start());
    EXPECT_NE(-1, control.refusal().indexOf(QStringLiteral("meldet")));
}

TEST_F(MobeatzPulseControlTest, AHighestLevelBelowTheCurrentOnePauses) {
    begin(130);
    control.setMaximumLevel(5);
    run(1, 130);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::AboveMaximum, last());
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseControlTest, TellsEveryChangeWithItsReason) {
    QSignalSpy noted(&control, &PulseControl::noted);
    begin(100);
    run(31, 100);
    const PulseEvent raised = control.events().constLast();
    EXPECT_EQ(PulseEvent::Raised, raised.kind);
    EXPECT_EQ(7, raised.level);
    EXPECT_NEAR(100, raised.heart, 1);
    EXPECT_NEAR(32, raised.second, 1);
    EXPECT_NE(-1, control.lastText().indexOf(QStringLiteral("Stufe 6 auf 7: Puls 10"))) << qPrintable(control.lastText());
    EXPECT_EQ(raised.second, control.lastSecond());
    EXPECT_EQ(2, noted.count());
    EXPECT_EQ(raised, PulseEvent::fromString(raised.toString()));
    EXPECT_FALSE(raised.toString().contains(QLatin1Char(',')));
}

TEST_F(MobeatzPulseControlTest, WaitsForTheEffectBeforeItRaisesAgain) {
    begin(100);
    run(59, 100);
    EXPECT_EQ(QList<int>{7}, sent()) << "after 30 seconds";
    run(28, 100);
    EXPECT_TRUE(sent().isEmpty()) << "1.5 times the delay after a raise";
    run(4, 100);
    EXPECT_EQ(QList<int>{10}, sent());
    // With a slow pulse the effect takes longer
    control.setMaximumLevel(20);
    control.setDelay(60);
    run(85, 100);
    EXPECT_EQ(2, count(0, {PulseEvent::Raised}));
    run(8, 100);
    EXPECT_EQ(3, count(0, {PulseEvent::Raised}));
}

TEST_F(MobeatzPulseControlTest, LowersAgainOnlyAfterAMinuteUnlessThePulseIsMuchTooHigh) {
    trainer.sends = PulseTrainer::OfTheLevel;
    control.setMaximumLevel(25);
    trainer.press(14);
    begin(137);
    run(85, 137); // first down to the power that may fit, in some steps
    EXPECT_EQ(1, count(0, {PulseEvent::Lowered}));
    EXPECT_EQ(7, resistance.level());
    run(60, 137);
    EXPECT_EQ(2, count(0, {PulseEvent::Lowered}));
    run(31, 145);
    EXPECT_EQ(3, count(0, {PulseEvent::Lowered}));
}

TEST_F(MobeatzPulseControlTest, AfterLoweringItDoesNotRaiseFor3MinutesAndNotToThatPowerFor10) {
    trainer.sends = PulseTrainer::OfTheLevel;
    begin(137);
    run(32, 137);
    EXPECT_EQ(1, count(0, {PulseEvent::Lowered}));
    run(170, 110);
    EXPECT_EQ(0, raised(0));
    run(400, 110);
    EXPECT_EQ(5, resistance.level()) << "level 6 was too much";
    run(60, 110);
    EXPECT_GE(resistance.level(), 6);
}

// What was too much with 60 rpm is not with 45
TEST_F(MobeatzPulseControlTest, TheSameLevelWithFewerWattsIsNotTooMuch) {
    trainer.sends = PulseTrainer::OfTheLevel;
    begin(137);
    run(32, 137);
    trainer.setCadence(45);
    run(170, 110);
    EXPECT_EQ(0, raised(0));
    run(120, 110);
    EXPECT_GE(resistance.level(), 6);
}

// With the same power the pulse is lower when the person pedals slower
TEST_F(MobeatzPulseControlTest, WithASlowerCadenceMayNeedMoreWattsThanWereTooMuch) {
    trainer.sends = PulseTrainer::OfTheLevel;
    control.setMaximumLevel(12);
    begin(137);
    run(32, 137);
    trainer.setCadence(45);
    run(170, 110);
    EXPECT_EQ(0, raised(0)) << "the 3 minutes stay";
    run(320, 110);
    EXPECT_GE(resistance.level(), 10) << "104 W, before it was too much with 102";
}

// and higher when faster: the power it held is only right again when the pulse has shown that
TEST_F(MobeatzPulseControlTest, WithAFasterCadenceItWaitsForThePulseBeforeItRaises) {
    trainer.sends = PulseTrainer::OfTheLevel;
    trainer.press(10);
    begin(128);
    run(40, 128);
    trainer.setCadence(95);
    run(12, 128);
    const QList<int> relieved = sent();
    ASSERT_FALSE(relieved.isEmpty());
    trainer.setCadence(72); // still faster than before, now with too few watts
    run(50, 128);
    EXPECT_TRUE(sent().isEmpty());
    run(60, 128);
    EXPECT_FALSE(sent().isEmpty());
}

TEST_F(MobeatzPulseControlTest, RaisesOnlyWithAPulseOfNow) {
    begin(100);
    run(26, 100);
    run(8, 0); // the pulse is late, but not yet missing
    EXPECT_TRUE(sent().isEmpty());
    run(6, 100);
    EXPECT_EQ(QList<int>{7}, sent());
}

// The song changes: the pulse does not know it yet
TEST_F(MobeatzPulseControlTest, LowersAtOnceWhenThePersonPedalsFaster) {
    trainer.sends = PulseTrainer::OfTheLevel;
    trainer.press(10);
    begin(130);
    run(30, 130);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_NEAR(138, control.power(), 1); // 60 rpm at level 10
    trainer.setCadence(80);
    run(12, 130);
    const QList<int> levels = sent();
    ASSERT_FALSE(levels.isEmpty());
    EXPECT_NEAR(6, levels.last(), 1) << "80 rpm at level 6 are 136 W";
    EXPECT_EQ(PulseEvent::Relieved, last());
    const QString first = control.events().at(1).text();
    EXPECT_TRUE(first.startsWith("Stufe 10 auf ") && first.endsWith("W statt 138 W, die der Puls braucht")) << qPrintable(first);
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_EQ(ResistanceControl::HeartRate, resistance.owner());
    EXPECT_EQ(PowerControl::Off, power.state()) << "it works for this one";
}

TEST_F(MobeatzPulseControlTest, HoldsThePowerWhenThePersonPedalsSlower) {
    trainer.sends = PulseTrainer::OfTheLevel;
    trainer.setCadence(80);
    begin(128);
    run(30, 128);
    trainer.setCadence(60);
    int level = 6, before = -30;
    for (int second = 0; second < 300; second++) {
        run(1, 128);
        for (const int next : sent()) {
            EXPECT_GT(next, level);
            EXPECT_GE(second - before, 30);
            EXPECT_EQ(PulseEvent::Loaded, last());
            level = next;
            before = second;
        }
    }
    EXPECT_NEAR(10, level, 1) << "80 rpm at level 6 are 136 W, 60 rpm at level 10 are 138 W";
}

// A trainer leaves out a value now and then, several times in a training
TEST_F(MobeatzPulseControlTest, AMissingPowerValueIsNoStandstillForTheModel) {
    run(170, 120);
    const int values = control.model().values();
    ASSERT_GT(values, 0);
    trainer.sends = PulseTrainer::None;
    run(2, 120);
    trainer.sends = PulseTrainer::Even;
    run(58, 120);
    EXPECT_EQ(values + 6, control.model().values()) << "it goes on learning";
}

TEST_F(MobeatzPulseControlTest, AStandstillIsOneForTheModel) {
    run(170, 120);
    const int values = control.model().values();
    ASSERT_GT(values, 0);
    trainer.setCadence(0);
    run(2, 120);
    trainer.setCadence(60);
    run(58, 120);
    EXPECT_EQ(values, control.model().values());
}

/** The person has pedaled with 80 rpm and now does with 60: the level would go up to hold the power. */
class MobeatzPulseHoldingTest : public PulseTraining {
  protected:
    void SetUp() override {
        trainer.sends = PulseTrainer::OfTheLevel;
        trainer.setCadence(80);
        begin(128);
        run(40, 128);
        trainer.setCadence(60);
        EXPECT_TRUE(sent().isEmpty());
    }
};

TEST_F(MobeatzPulseHoldingTest, RaisesWithoutAnyReasonAgainstIt) {
    run(60, 128);
    EXPECT_FALSE(sent().isEmpty());
}

TEST_F(MobeatzPulseHoldingTest, NotWithoutAPulse) {
    run(29, 0);
    EXPECT_EQ(Control::Active, control.state());
    run(60, 0);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseHoldingTest, NotWithAnImplausiblePulse) {
    run(120, 65);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseHoldingTest, NotWithAPulseThatStandsStill) {
    for (int i = 0; i < 200; i++) {
        trainer.setHeart(128);
        run(1, 0);
        if (i < 35) // the pulse has just moved, that is no standstill yet
            sent();
    }
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(Control::Active, control.state());
}

TEST_F(MobeatzPulseHoldingTest, NotAboveTheTarget) {
    run(300, 132);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseHoldingTest, NotAboveTheHighestLevel) {
    control.setMaximumLevel(7);
    run(600, 128);
    EXPECT_EQ(QList<int>{7}, sent());
}

TEST_F(MobeatzPulseHoldingTest, NotWhileNobodyPedals) {
    trainer.setCadence(0);
    run(300, 128);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(Control::Active, control.state());
    trainer.setCadence(60);
    run(29, 128);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseHoldingTest, NotFor3MinutesAfterThePulseWasTooHigh) {
    run(45, 137);
    ASSERT_FALSE(sent().isEmpty());
    EXPECT_EQ(PulseEvent::Lowered, last());
    run(130, 128);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseHoldingTest, NotWithoutWatts) {
    trainer.sends = PulseTrainer::None;
    run(300, 128);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_NE(-1, control.status().indexOf(QStringLiteral("Keine Watt")));
}

// The trainer sends no more watts: the way down must not depend on them
TEST_F(MobeatzPulseControlTest, LowersAlsoWithoutWattsButNeverRaises) {
    begin(130);
    trainer.sends = PulseTrainer::None;
    run(300, 110);
    EXPECT_TRUE(sent().isEmpty());
    run(100, 150); // not at once: a jump of 40 is implausible at first
    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
    const QList<int> levels = sent();
    ASSERT_GE(levels.size(), 2);
    EXPECT_EQ(5, levels.first());
    run(900, 110);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPulseControlTest, DoesNotStartWithoutWatts) {
    trainer.sends = PulseTrainer::None;
    run(5, 110);
    EXPECT_FALSE(control.start());
    EXPECT_NE(-1, control.refusal().indexOf(QStringLiteral("keine Watt")));
}

TEST_F(MobeatzPulseControlTest, ALevelByHandPausesIt) {
    begin(100);
    resistance.setByHand(9);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::Intervened, last());
    sent();
    run(300, 100);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_TRUE(control.start());
    run(33, 100);
    EXPECT_EQ(10, resistance.level()) << "goes on from the level of the person";
}

TEST_F(MobeatzPulseControlTest, TheWindowIsUpToThePerson) {
    EXPECT_EQ(5, control.window());
    control.setWindow(1);
    EXPECT_EQ(3, control.window());
    control.setWindow(20);
    EXPECT_EQ(10, control.window());
    begin(122);
    run(120, 122);
    EXPECT_TRUE(sent().isEmpty());
    control.setWindow(5);
    run(5, 122);
    EXPECT_EQ(QList<int>{7}, sent());
}

TEST_F(MobeatzPulseControlTest, TheDelayStaysInItsLimits) {
    EXPECT_EQ(38, control.delay());
    control.setDelay(5);
    EXPECT_EQ(20, control.delay());
    control.setDelay(300);
    EXPECT_EQ(90, control.delay());
}

// Packets of the trainer in, bytes to the trainer out
TEST_F(MobeatzPulseControlTest, WorksThroughTheDriverOfTheCrosstrainer) {
    using Access = TreadmillHeartRateTestAccess;
    RecordingElliptical device;
    Access::selectMatrix(device);
    Access::connectWithoutBluetooth(device);
    Access::feedResistanceRange(device, QByteArray::fromHex("0a 00 2c 01 0a 00")); // levels 1 to 30
    device.setPaused(false);
    const auto train = [&](int seconds, int level, int heart) {
        for (int i = 0; i < seconds; i++) {
            // 8 km/h, 110 steps a minute, the level, 148 W, the pulse
            QByteArray packet = QByteArray::fromHex("88 09 00 20 03 6e 00 6e 00 0c 00 94 00 83 00");
            packet[9] = char(level);
            packet[13] = char(heart == 0 ? 0 : heart + i % 2);
            Access::feed(device, packet);
            Access::update(device);
            now += 1000;
            tick(&device);
        }
    };
    control.setMaximumLevel(30);
    train(3, 26, 100);
    ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
    train(28, 26, 100);
    EXPECT_TRUE(device.written.isEmpty());
    train(4, 26, 100);
    ASSERT_EQ(1, device.written.size());
    EXPECT_EQ("04 0e 01", device.written.at(0).toHex(' ')); // level 27 in tenths
    train(3, 26, 100); // reports late
    train(10, 27, 100);
    EXPECT_EQ(Control::Active, control.state());

    train(3, 24, 100); // the person presses a button
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::Intervened, last());
    ASSERT_TRUE(control.start());
    train(35, 24, 0); // the belt slips
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ(PulseEvent::NoPulse, last());
    EXPECT_EQ(1, device.written.size());
}

TEST_F(MobeatzPulseControlTest, EveryKindOfEventSurvivesTheDatabase) {
    for (int kind = PulseEvent::Started; kind <= PulseEvent::Loaded; kind++) {
        const PulseEvent event{312, PulseEvent::Kind(kind), 8, 118, 130, 10, 7, 141, 150};
        EXPECT_EQ(kind, PulseEvent::fromString(event.toString()).kind);
        EXPECT_EQ(event.text(), PulseEvent::fromString(event.toString()).text());
        EXPECT_NE(PulseEvent().text(), event.text());
    }
    EXPECT_EQ(PulseEvent::Unknown, PulseEvent::fromString(QStringLiteral("3 later 1 2 3 4")).kind);
    // Of a training with an earlier version
    EXPECT_EQ("Stufe 7 auf 8: Puls 118 unter dem Ziel 130",
              PulseEvent::fromString(QStringLiteral("312 raised 8 118 130 10")).text().toStdString());
    EXPECT_EQ("Stufe 9 auf 6: 182 W statt 150 W, die der Puls braucht",
              PulseEvent::fromString(QStringLiteral("312 relieved 6 118 130 10 9 182 150")).text().toStdString());
}

// ---- The app says the level, the person sets it (Halbautomatik)

/** A trainer that takes no levels, on level 6. */
class MobeatzPulseGuidanceTest : public PulseTraining {
  protected:
    void beginGuided(double heart) {
        trainer.takesLevels = false;
        trainer.sends = PulseTrainer::OfTheLevel;
        run(10, heart);
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
    }
    void TearDown() override { EXPECT_TRUE(sent().isEmpty()) << "a trainer without a control point gets nothing"; }
};

TEST_F(MobeatzPulseGuidanceTest, SaysTheLevelAndWaitsForThePerson) {
    beginGuided(110);
    run(60, 110);
    EXPECT_EQ(7, resistance.wanted());
    run(60, 110); // nobody has to hurry, and meanwhile it knows that the pulse stays there
    const int wanted = resistance.wanted();
    EXPECT_GE(wanted, 8);
    EXPECT_LE(wanted, 6 + PowerControl::largestGuess);
    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
    EXPECT_EQ(PulseEvent::Started, last()) << "nothing has changed yet";
    trainer.press(wanted);
    run(2, 110);
    EXPECT_EQ(PulseEvent::Raised, last());
    EXPECT_EQ(QStringLiteral("Stufe 6 auf %1: Puls 110 unter dem Ziel 130").arg(wanted), control.lastText().replace("111", "110"));
    EXPECT_EQ(wanted, resistance.wanted());
    run(20, 110);
    EXPECT_EQ(wanted, resistance.wanted()) << "the pulse needs time, from the moment she has set it";
}

TEST_F(MobeatzPulseGuidanceTest, AnotherLevelIsNoReasonToPause) {
    beginGuided(110);
    run(60, 110);
    ASSERT_EQ(7, resistance.wanted());
    for (const int level : {8, 9, 10}) {
        trainer.press(level);
        run(2, 110);
    }
    run(5, 110);
    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
    EXPECT_EQ("Stufe 6 auf 10: Puls 110 unter dem Ziel 130", control.lastText().replace("111", "110"));
    trainer.press(8);
    run(25, 110);
    EXPECT_EQ(PulseEvent::SetByPerson, last());
    EXPECT_EQ("Stufe 10 auf 8 von dir gestellt", control.lastText());
    EXPECT_EQ(8, resistance.wanted()) << "it goes on from there";
    run(80, 110);
    EXPECT_GE(resistance.wanted(), 9);
    EXPECT_EQ(Control::Active, control.state());
}

TEST_F(MobeatzPulseGuidanceTest, LowersWhenThePulseIsTooHigh) {
    beginGuided(130);
    run(60, 130);
    EXPECT_EQ(6, resistance.wanted());
    run(40, 145);
    const int wanted = resistance.wanted();
    EXPECT_LE(wanted, 5);
    run(30, 140);
    EXPECT_LE(resistance.wanted(), wanted) << "still, as long as she has not set it";
    trainer.press(resistance.wanted());
    run(3, 140);
    EXPECT_EQ(PulseEvent::Lowered, last());
    run(35, 130);
    EXPECT_LE(resistance.wanted(), wanted);
}

TEST_F(MobeatzPulseGuidanceTest, ARaiseIsTakenBackWhenThePulseRisesByItself) {
    beginGuided(110);
    run(60, 110);
    ASSERT_EQ(7, resistance.wanted());
    for (int heart = 112; heart < 134; heart += 2)
        run(3, heart);
    EXPECT_EQ(6, resistance.wanted());
}

TEST_F(MobeatzPulseGuidanceTest, FasterPedalingLowersBeforeThePulseKnows) {
    beginGuided(130);
    trainer.press(9);
    run(60, 130);
    trainer.setCadence(90);
    run(4, 130);
    EXPECT_EQ(9, resistance.wanted()) << "it may be only some fast strokes";
    run(3, 130);
    EXPECT_LE(resistance.wanted(), 6);
}

TEST_F(MobeatzPulseGuidanceTest, WithAPulseMuchTooHighFasterPedalingLowersAtOnce) {
    beginGuided(130);
    trainer.press(9);
    run(60, 130);
    trainer.setCadence(90);
    run(3, 139);
    EXPECT_LE(resistance.wanted(), 6);
}

TEST_F(MobeatzPulseGuidanceTest, AtTheHighestPulseFasterPedalingLowersAtOnce) {
    control.setWindow(10);
    control.setTarget(179);
    settings.qsettings.setValue(HeartZones::maximumKey, 180);
    settings.qsettings.sync();
    const int target = control.target();
    beginGuided(target);
    trainer.press(9);
    run(60, target);
    trainer.setCadence(90);
    run(3, 180);
    EXPECT_LE(resistance.wanted(), 6) << "with a target of " << target;
}

TEST_F(MobeatzPulseGuidanceTest, NeitherAboveTheHighestLevelNorPausedThere) {
    trainer.press(14); // 10 is the highest one
    beginGuided(110);
    run(2, 110);
    EXPECT_EQ(10, resistance.wanted());
    trainer.press(10);
    run(120, 110);
    EXPECT_EQ(10, resistance.wanted());
    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
}

} // namespace
