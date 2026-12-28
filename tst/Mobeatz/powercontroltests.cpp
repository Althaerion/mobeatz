#include "devices/horizontreadmill/horizontreadmill.h"
#include "driveraccess.h"
#include "powertraining.h"
#include "resistancebar.h"

#include <QSignalSpy>

namespace {

class MobeatzPowerControlTest : public PowerTraining {};

TEST_F(MobeatzPowerControlTest, IsOffUntilThePersonSwitchesItOn) {
    trainer.cadence = 45; // 90 W
    run(300);
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());

    EXPECT_TRUE(control.start());
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_EQ(ResistanceControl::Power, resistance.owner());
    run(60);
    EXPECT_GT(resistance.level(), 8);
}

TEST_F(MobeatzPowerControlTest, IsOffAfterARestartAndRemembersOnlyTheNumbers) {
    begin();
    PowerControl restarted;
    ResistanceControl other;
    restarted.connectTo(&other);
    restarted.update(live, &trainer, 0);
    EXPECT_EQ(Control::Off, restarted.state());
    EXPECT_EQ(120, restarted.target());
    EXPECT_EQ(20, restarted.maximumLevel());
}

TEST_F(MobeatzPowerControlTest, IsNotThereWhileTheFunctionIsOff) {
    begin();
    EXPECT_TRUE(control.offered());
    QSettings().remove(QStringLiteral("mobeatz/functions/powerHold")); // off as preset
    run(1);
    EXPECT_FALSE(control.offered());
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());
    EXPECT_FALSE(control.start());
}

TEST_F(MobeatzPowerControlTest, KeepsTheTargetInItsLimits) {
    control.setTarget(5);
    EXPECT_EQ(30, control.target());
    control.setTarget(900);
    EXPECT_EQ(500, control.target());
}

// 5 percent, at least 8 W
TEST_F(MobeatzPowerControlTest, LeavesTheLevelAloneInTheWindow) {
    const struct {
        int target;
        double power;
        bool inside;
    } cases[] = {{100, 92.5, true},  {100, 107.5, true}, {100, 91, false}, {100, 109, false},
                 {300, 286, true},   {300, 314, true},   {300, 284, false}, {300, 316, false}};
    for (const auto &one : cases) {
        SCOPED_TRACE(testing::Message() << one.power << " of " << one.target);
        trainer.basis = one.power / 60 - 8 * 0.15;
        trainer.press(8);
        control.setTarget(one.target);
        begin();
        run(11);
        EXPECT_EQ(one.inside, sent().isEmpty());
        control.stop();
    }
}

TEST_F(MobeatzPowerControlTest, RaisesOneLevelAtATimeWith10SecondsBetween) {
    control.setTarget(170);
    begin();
    int level = 8, before = 0;
    for (int second = 1; second <= 80; second++) {
        run(1);
        for (const int next : sent()) {
            EXPECT_EQ(level + 1, next);
            EXPECT_GE(second - before, 10);
            level = next;
            before = second;
        }
    }
    EXPECT_EQ(13, level); // 165 W
    EXPECT_TRUE(shows("im Ziel")) << qPrintable(control.status());
}

TEST_F(MobeatzPowerControlTest, LowersOneLevelAtATimeWith10SecondsBetween) {
    control.setTarget(75);
    begin();
    int level = 8, before = 0;
    for (int second = 1; second <= 120; second++) {
        run(1);
        for (const int next : sent()) {
            EXPECT_EQ(level - 1, next);
            EXPECT_GE(second - before, 10);
            level = next;
            before = second;
        }
    }
    EXPECT_EQ(3, level); // 75 W
}

TEST_F(MobeatzPowerControlTest, NeverGoesAboveTheHighestLevelOfThePersonNorOfTheTrainer) {
    control.setTarget(500);
    control.setMaximumLevel(10);
    begin();
    run(300);
    EXPECT_EQ((QList<int>{9, 10}), sent());
    EXPECT_TRUE(shows("Höchststufe")) << qPrintable(control.status());
    control.stop();

    control.setMaximumLevel(50);
    trainer.press(29); // the trainer has 30
    begin();
    run(300);
    EXPECT_EQ(QList<int>{30}, sent());
}

TEST_F(MobeatzPowerControlTest, NeverGoesBelowTheFirstLevel) {
    control.setTarget(30);
    trainer.press(2);
    begin();
    run(120);
    EXPECT_EQ(QList<int>{1}, sent());
}

// A level that is 24 W: there is none in the window
TEST_F(MobeatzPowerControlTest, DoesNotSwingBetweenTwoLevelsWhenNoneIsInTheWindow) {
    trainer.perLevel = 0.4;
    trainer.basis = 110.0 / 60 - 8 * 0.4; // 110 W, then 134 W
    begin();
    run(600);
    EXPECT_EQ((QList<int>{9, 8}), sent());
    EXPECT_TRUE(shows("nächste Stufe")) << qPrintable(control.status());
    trainer.cadence = 52; // now it fits: 116 W
    run(60);
    EXPECT_EQ(QList<int>{9}, sent());
}

TEST_F(MobeatzPowerControlTest, LowersWithoutWaitingWhenThePersonPedalsFaster) {
    trainer.press(14);
    control.setTarget(174);
    begin();
    run(2); // the 10 seconds after a change are not over
    trainer.cadence = 85; // 247 W: level 14 * 174 / 247 = 10, but at most 3 levels
    run(1);
    EXPECT_TRUE(sent().isEmpty()) << "one second is no change of the cadence";
    run(1);
    EXPECT_EQ(QList<int>{11}, sent());
    EXPECT_TRUE(tells("Schneller Tritt, Stufe 14 auf 11")) << qPrintable(control.lastText());
    run(2); // 208 W, as soon as the trainer shows the effect: 11 * 174 / 208 = 9
    EXPECT_EQ(QList<int>{9}, sent());
}

TEST_F(MobeatzPowerControlTest, DoesNotRelieveInTheWindowNorBelowTheFirstLevel) {
    trainer.press(14);
    control.setTarget(250);
    begin();
    run(5);
    trainer.cadence = 85; // 247 W
    run(8);
    EXPECT_TRUE(sent().isEmpty());
    control.stop();

    trainer.press(2);
    trainer.cadence = 50;
    control.setTarget(55);
    begin();
    run(5);
    trainer.cadence = 90;
    run(60);
    EXPECT_EQ(QList<int>{1}, sent());
}

TEST_F(MobeatzPowerControlTest, GoesStraightToTheLevelWhenItKnowsTheTrainer) {
    learn();
    control.setTarget(183); // level 15 at 60 rpm
    begin();
    run(9);
    EXPECT_TRUE(sent().isEmpty());
    run(3);
    EXPECT_EQ(QList<int>{15}, sent());
    run(20);
    EXPECT_TRUE(sent().isEmpty());
    control.stop();
    control.setTarget(100); // level 6: 102 W
    begin();
    run(60);
    EXPECT_EQ(QList<int>{6}, sent());
}

// In doubt a few levels: it knows those near the present one, but not the one for the target
TEST_F(MobeatzPowerControlTest, GoesUpTo3LevelsWhenItDoesNotKnowTheLevelForTheTarget) {
    for (const int level : {5, 6, 7, 8}) {
        for (const double cadence : {50.0, 60.0, 70.0}) {
            trainer.press(level);
            trainer.cadence = cadence;
            run(20);
        }
    }
    trainer.cadence = 60;
    run(10);
    control.setTarget(210); // level 18
    begin();
    run(12);
    const QList<int> first = sent();
    ASSERT_EQ(1, first.size());
    EXPECT_GT(first.first(), 9) << "it knows more than nothing";
    EXPECT_LE(first.first(), 11);
}

TEST_F(MobeatzPowerControlTest, GoesStraightAcrossLevelsItHasNeverSeen) {
    for (const int level : {17, 4}) {
        for (const double cadence : {50.0, 60.0, 70.0}) {
            trainer.press(level);
            trainer.cadence = cadence;
            run(30);
        }
    }
    trainer.cadence = 60;
    run(10);
    control.setTarget(201); // level 17
    begin();
    run(12);
    const QList<int> first = sent();
    ASSERT_EQ(1, first.size());
    EXPECT_NEAR(17, first.first(), 1);
}

TEST_F(MobeatzPowerControlTest, GoesStraightOnlyToTheHighestLevelOfThePerson) {
    learn();
    control.setMaximumLevel(13);
    control.setTarget(220);
    begin();
    run(60);
    EXPECT_EQ(QList<int>{13}, sent());
    EXPECT_TRUE(shows("Höchststufe")) << qPrintable(control.status());
}

// The level for a cadence that does not stay would be the wrong one
TEST_F(MobeatzPowerControlTest, LowersAtMost3LevelsWhileTheCadenceChanges) {
    learn();
    trainer.press(16);
    control.setTarget(192); // at 60 rpm
    begin();
    run(20);
    EXPECT_TRUE(sent().isEmpty());
    for (int i = 0; i < 20; i++) {
        trainer.cadence = i % 2 ? 66 : 54;
        if (i == 6)
            control.setTarget(80); // level 4
        run(1);
    }
    int level = 16;
    for (const int next : sent()) {
        EXPECT_GE(next, level - 3);
        level = next;
    }
    EXPECT_LT(level, 16);
}

TEST_F(MobeatzPowerControlTest, GoesStraightToTheLevelForTheNewCadenceOnceItIsSteady) {
    learn();
    trainer.press(8);
    trainer.cadence = 80;
    run(20);
    control.setTarget(160); // level 8 at 80 rpm
    begin();
    run(20);
    EXPECT_TRUE(sent().isEmpty());
    for (double cadence = 80; cadence >= 60; cadence -= 4) {
        trainer.cadence = cadence;
        run(1);
        EXPECT_TRUE(sent().isEmpty()) << cadence;
    }
    run(12);
    EXPECT_EQ(QList<int>{12}, sent()) << "156 W at 60 rpm";
    run(60);
    EXPECT_TRUE(sent().isEmpty());
}

// A brake that is still on its way is no person who has pressed a button
TEST_F(MobeatzPowerControlTest, WaitsForATrainerThatPassesEveryLevelOnTheWay) {
    learn();
    for (const int travel : {1, 2}) {
        SCOPED_TRACE(travel);
        trainer.press(4);
        trainer.travel = 0;
        run(20);
        trainer.travel = travel;
        control.setTarget(192); // level 16
        begin();
        run(60);
        EXPECT_EQ(QList<int>{16}, sent());
        EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
        control.stop();
    }
}

TEST_F(MobeatzPowerControlTest, RelievesToTheLevelForTheNewCadence) {
    learn();
    trainer.press(12);
    control.setTarget(156);
    begin();
    run(12);
    trainer.cadence = 85; // level 7: 157 W
    run(2);
    EXPECT_EQ(QList<int>{7}, sent());
    run(20);
    EXPECT_TRUE(sent().isEmpty());
    trainer.cadence = 60; // and back: not faster than ever
    run(5);
    EXPECT_TRUE(sent().isEmpty());
    run(8);
    EXPECT_EQ(QList<int>{12}, sent());
}

TEST_F(MobeatzPowerControlTest, AReliefIsNeverMoreThan6Levels) {
    learn();
    trainer.press(16);
    control.setTarget(160);
    trainer.cadence = 50;
    begin();
    run(5);
    trainer.cadence = 85; // level 7
    run(2);
    EXPECT_EQ(QList<int>{10}, sent());
    run(2);
    EXPECT_EQ(QList<int>{7}, sent());
}

TEST_F(MobeatzPowerControlTest, StaysOnTheNearerLevelWhenNoneIsInTheWindow) {
    trainer.perLevel = 0.4;
    trainer.basis = 110.0 / 60 - 8 * 0.4; // 110 W, then 134 W
    for (const int level : {8, 9, 10}) {
        trainer.press(level);
        run(15);
    }
    trainer.press(8);
    run(10);
    control.setTarget(120);
    begin();
    run(300);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_TRUE(shows("weiter weg")) << qPrintable(control.status());
    control.setTarget(125);
    run(300);
    EXPECT_EQ(QList<int>{9}, sent()) << "134 W are nearer, and it stays there";
}

// Another trainer under the same name, a repaired one
TEST_F(MobeatzPowerControlTest, DoesNotBelieveAModelThatIsFarOff) {
    learn();
    trainer.basis *= 1.4;
    trainer.perLevel *= 1.4; // 168 W on level 8
    control.setTarget(120);
    begin();
    run(11);
    EXPECT_EQ(QList<int>{7}, sent());
}

TEST_F(MobeatzPowerControlTest, KnowsTheTrainerAgainAfterARestart) {
    learn();
    control.trainingStarted();
    PowerControl restarted;
    restarted.connectTo(&resistance);
    restarted.setTarget(183);
    const auto train = [&](int seconds) {
        for (int i = 0; i < seconds; i++) {
            run(1);
            restarted.update(live, &trainer, now);
        }
    };
    train(2);
    ASSERT_TRUE(restarted.start()) << qPrintable(restarted.refusal());
    sent();
    train(12);
    EXPECT_EQ(QList<int>{15}, sent());
}

TEST_F(MobeatzPowerControlTest, LearnsNothingWhileTheFunctionIsOff) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/powerHold"), false);
    settings.qsettings.sync();
    run(1);
    learn();
    control.trainingStarted();
    EXPECT_TRUE(settings.qsettings.allKeys().filter(QStringLiteral("power_model")).isEmpty());
}

TEST_F(MobeatzPowerControlTest, TheWindowCanBeSet) {
    EXPECT_EQ(5, control.window());
    control.setWindow(1);
    EXPECT_EQ(3, control.window());
    control.setWindow(50);
    EXPECT_EQ(10, control.window());
    control.setTarget(130);
    begin(); // 120 W
    run(60);
    EXPECT_TRUE(sent().isEmpty()) << "13 W";
    control.setWindow(5);
    run(2);
    EXPECT_EQ(QList<int>{9}, sent());
}

TEST_F(MobeatzPowerControlTest, WithoutValuesItChangesNothingAndPausesAfter30Seconds) {
    for (const Packets missing : {None, WithoutPower}) {
        SCOPED_TRACE(missing);
        packets = Complete;
        control.setTarget(120);
        begin();
        run(9);
        control.setTarget(200);
        packets = missing;
        run(26);
        EXPECT_TRUE(sent().isEmpty());
        EXPECT_EQ(Control::Active, control.state());
        EXPECT_TRUE(shows("Keine Watt")) << qPrintable(control.status());
        run(5);
        EXPECT_EQ(Control::Paused, control.state());
        EXPECT_TRUE(tells("keine Watt")) << qPrintable(control.lastText());
        EXPECT_FALSE(control.start());
        packets = Complete;
        run(120);
        EXPECT_EQ(Control::Paused, control.state()) << "it never begins again by itself";
        EXPECT_TRUE(sent().isEmpty());
        EXPECT_TRUE(control.start());
        control.stop();
        sent();
    }
}

TEST_F(MobeatzPowerControlTest, NeverRaisesWhileNobodyPedalsOrTheCadenceIsUneven) {
    begin();
    run(20);
    trainer.cadence = 0;
    run(300);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_TRUE(shows("Kein Tritt")) << qPrintable(control.status());

    for (int i = 0; i < 12; i++) { // 60 to 100 W, never the same
        trainer.cadence = 30;
        run(4);
        trainer.cadence = 50;
        run(4);
    }
    EXPECT_TRUE(sent().isEmpty());
    trainer.cadence = 50;
    run(12);
    EXPECT_EQ(QList<int>{9}, sent());
}

TEST_F(MobeatzPowerControlTest, WaitsForTheNewCadenceToStayBeforeItRaises) {
    begin();
    run(20);
    for (double cadence = 60; cadence > 45; cadence -= 1) {
        trainer.cadence = cadence;
        run(1);
        EXPECT_TRUE(sent().isEmpty()) << cadence;
    }
    run(2);
    EXPECT_TRUE(sent().isEmpty());
    run(9);
    EXPECT_EQ(QList<int>{9}, sent());
}

TEST_F(MobeatzPowerControlTest, PausesWhenThePersonSetsALevelAtTheTrainer) {
    begin();
    run(20);
    trainer.press(5); // 93 W: the app would raise
    run(3);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(tells("Stufe 5 von Hand")) << qPrintable(control.lastText());
    run(300);
    EXPECT_TRUE(sent().isEmpty());

    EXPECT_TRUE(control.start());
    sent();
    run(12);
    EXPECT_EQ(QList<int>{8}, sent()) << "from the level of the person to the one it knows by now";
}

// Back to the level before the change of the app: that could also be a late report
TEST_F(MobeatzPowerControlTest, NeverRaisesAgainstThePersonWhoTakesAChangeBack) {
    control.setTarget(170);
    begin();
    run(12);
    EXPECT_EQ(QList<int>{9}, sent());
    trainer.press(8);
    run(60);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(tells("von Hand")) << qPrintable(control.lastText());
}

TEST_F(MobeatzPowerControlTest, MinusInTheAppPausesItUntilThePersonGoesOn) {
    ResistanceBar bar{&resistance, {&control}};
    control.setTarget(170);
    begin();
    bar.update(&trainer);
    EXPECT_EQ("power", bar.mode());
    run(5);
    bar.step(-1);
    EXPECT_EQ(QList<int>{7}, sent());
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_EQ("Pausiert: Stufe 7 von Hand gewählt", bar.status());
    run(120);
    EXPECT_TRUE(sent().isEmpty());

    EXPECT_EQ("Weiter", bar.action());
    EXPECT_TRUE(bar.act());
    EXPECT_EQ(Control::Active, control.state());
    sent();
    run(12);
    EXPECT_EQ(QList<int>{8}, sent()) << "from the level of the person";
}

// The Höchststufe for all that the app does
TEST_F(MobeatzPowerControlTest, NeverGoesAboveTheHighestLevelForEverything) {
    resistance.setMaximumLevel(9);
    EXPECT_EQ(9, control.maximumLevel());
    control.setTarget(500);
    begin();
    run(120);
    EXPECT_EQ(QList<int>{9}, sent());
}

TEST_F(MobeatzPowerControlTest, ALateTrainerIsNoIntervention) {
    control.setTarget(170);
    for (const int delay : {3, 6, 9, 11}) {
        trainer.delay = delay;
        begin();
        run(120);
        EXPECT_EQ(Control::Active, control.state()) << delay << qPrintable(control.lastText());
        EXPECT_NEAR(170, trainer.power(resistance.reported()), 5) << delay;
        control.stop();
        trainer.press(8);
        run(30);
        sent();
    }
}

TEST_F(MobeatzPowerControlTest, PausesWhenTheTrainerDoesNotReportTheLevel) {
    trainer.obeys = false;
    control.setTarget(170);
    begin();
    run(35);
    EXPECT_EQ(QList<int>{9}, sent());
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(tells("bestätigt")) << qPrintable(control.lastText());
    run(300);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPowerControlTest, ABrokenConnectionPausesItUntilThePersonGoesOn) {
    control.setTarget(170);
    begin();
    trainer.online = false;
    run(1);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(control.interrupted());
    EXPECT_TRUE(tells("Verbindung")) << qPrintable(control.lastText());
    EXPECT_FALSE(control.start());
    trainer.online = true;
    run(300);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(sent().isEmpty()) << "nothing goes on by itself";
    EXPECT_TRUE(control.start());
    EXPECT_FALSE(control.interrupted());
    sent();
    run(12);
    EXPECT_EQ(QList<int>{9}, sent());
}

TEST_F(MobeatzPowerControlTest, AnotherTrainerPausesItToo) {
    begin();
    PowerTrainer other(8);
    other.setSeconds(5);
    other.send();
    tick(&other);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(control.interrupted());
    EXPECT_TRUE(other.asked.isEmpty());
}

TEST_F(MobeatzPowerControlTest, APauseOfTheTrainingPausesItAndANewTrainingEndsIt) {
    control.setTarget(170);
    begin();
    trainer.setPaused(true);
    run(1);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(tells("angehalten")) << qPrintable(control.lastText());
    EXPECT_FALSE(control.start());
    trainer.setPaused(false);
    run(300);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(sent().isEmpty());

    EXPECT_TRUE(control.start());
    control.trainingStarted();
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());
    EXPECT_TRUE(control.lastText().isEmpty());
}

// The phone stopped the app in the background
TEST_F(MobeatzPowerControlTest, AfterTheAppStoodStillItWatchesFirst) {
    control.setTarget(170);
    begin();
    run(9);
    now += 15000;
    run(9);
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_TRUE(sent().isEmpty());

    now += 40000;
    run(1);
    EXPECT_EQ(Control::Paused, control.state());
}

TEST_F(MobeatzPowerControlTest, TakesTheResistanceFromAPlanAndGivesItBack) {
    run(2);
    resistance.allow(ResistanceControl::Plan);
    EXPECT_TRUE(control.replacesPlan());
    EXPECT_TRUE(control.start());
    EXPECT_FALSE(resistance.request(ResistanceControl::Plan, 12));

    resistance.allow(ResistanceControl::Plan);
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_EQ(ResistanceControl::Plan, resistance.owner());
    sent();
    control.setTarget(170);
    run(60);
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPowerControlTest, OnlyOneOfWattAndPulseSetsTheResistance) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
    settings.qsettings.sync();
    PulseControl pulse;
    pulse.connectTo(&resistance, &control);
    begin();
    pulse.update(live, &trainer, now);
    trainer.setHeart(100);
    pulse.update(live, &trainer, now);
    EXPECT_TRUE(pulse.start()) << qPrintable(pulse.refusal());
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_TRUE(control.start());
    EXPECT_EQ(PulseControl::Off, pulse.state());
    EXPECT_EQ(ResistanceControl::Power, resistance.owner());
}

TEST_F(MobeatzPowerControlTest, StopsAtOnceAndLeavesTheLevel) {
    control.setTarget(170);
    begin();
    run(11);
    EXPECT_EQ(QList<int>{9}, sent());
    control.stop();
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());
    run(300);
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(9, resistance.reported());
}

TEST_F(MobeatzPowerControlTest, SaysWhyItCannotBeSwitchedOn) {
    const auto refused = [this](const char *part) {
        EXPECT_FALSE(control.start());
        EXPECT_TRUE(control.refusal().contains(QString::fromUtf8(part))) << part << ": " << qPrintable(control.refusal());
        EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());
    };
    refused("Training");
    packets = WithoutPower;
    run(2);
    refused("keine Watt");
    packets = Complete;
    trainer.press(21);
    run(1);
    refused("Höchststufe");

    horizontreadmill treadmill(false, false);
    treadmill.rawRecorder.setReplaying(); // counts as connected
    tick(&treadmill);
    refused("Laufband");
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPowerControlTest, AHighestLevelBelowTheCurrentOnePauses) {
    begin();
    control.setMaximumLevel(5);
    run(1);
    EXPECT_EQ(Control::Paused, control.state());
    EXPECT_TRUE(tells("Höchststufe")) << qPrintable(control.lastText());
    EXPECT_TRUE(sent().isEmpty());
}

TEST_F(MobeatzPowerControlTest, TellsEveryChangeWithItsReason) {
    QSignalSpy noted(&control, &PowerControl::noted);
    control.setTarget(170);
    begin();
    run(11);
    EXPECT_EQ(QStringLiteral("Stufe 8 auf 9: 120 W unter dem Ziel 170 W"), control.lastText());
    EXPECT_NEAR(13, control.lastSecond(), 1);
    ASSERT_EQ(2, noted.count());
    EXPECT_TRUE(noted.at(1).at(0).toString().endsWith(QStringLiteral(" 8 9 120 60 170 ") + control.lastText()))
        << qPrintable(noted.at(1).at(0).toString());
}

// Packets of the trainer in, bytes to the trainer out
TEST_F(MobeatzPowerControlTest, WorksThroughTheDriverOfTheCrosstrainer) {
    using Access = TreadmillHeartRateTestAccess;
    RecordingElliptical device;
    Access::selectMatrix(device);
    Access::connectWithoutBluetooth(device);
    Access::feedResistanceRange(device, QByteArray::fromHex("0a 00 2c 01 0a 00")); // levels 1 to 30
    device.setPaused(false);
    const auto train = [&](int seconds, int level) {
        for (int i = 0; i < seconds; i++) {
            // 8 km/h, 110 steps a minute, the level, 148 W
            QByteArray packet = QByteArray::fromHex("88 09 00 20 03 6e 00 6e 00 0c 00 94 00 83 00");
            packet[9] = char(level);
            Access::feed(device, packet);
            Access::update(device);
            now += 1000;
            tick(&device);
        }
    };
    control.setMaximumLevel(30);
    control.setTarget(170);
    train(3, 12);
    ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
    train(9, 12);
    EXPECT_TRUE(device.written.isEmpty());
    train(3, 12);
    ASSERT_EQ(1, device.written.size());
    EXPECT_EQ("04 82 00", device.written.at(0).toHex(' ')); // level 13 in tenths
    control.setTarget(148);
    train(20, 13);
    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
    EXPECT_EQ(1, device.written.size());
    train(3, 10); // the person presses a button
    EXPECT_EQ(Control::Paused, control.state());
}

// ---- The app says the level, the person sets it (Halbautomatik)

/** A trainer that takes no levels and is known. Level 8 at 60 rpm are 120 W, a level more or less are 9 W. */
class MobeatzPowerGuidanceTest : public PowerTraining {
  protected:
    void beginAt(double level, int target) {
        learn();
        trainer.press(level);
        trainer.takesLevels = false;
        control.setTarget(target);
        run(20);
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
    }
    void TearDown() override { EXPECT_TRUE(sent().isEmpty()) << "a trainer without a control point gets nothing"; }
};

TEST_F(MobeatzPowerGuidanceTest, SaysTheLevelForTheTargetAndGoesOnFromTheOneThePersonSets) {
    beginAt(8, 156);
    run(15);
    EXPECT_EQ(12, resistance.wanted());
    run(60); // nobody has to hurry
    EXPECT_EQ(12, resistance.wanted());
    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
    for (const int level : {9, 10, 11, 12}) { // tapped
        trainer.press(level);
        run(2);
        EXPECT_EQ(12, resistance.wanted());
    }
    run(60);
    EXPECT_EQ(12, resistance.wanted());
    EXPECT_TRUE(shows("Watt im Ziel")) << qPrintable(control.status());
    EXPECT_EQ(Control::Active, control.state());
}

TEST_F(MobeatzPowerGuidanceTest, AnotherLevelIsNoReasonToPause) {
    beginAt(8, 156);
    run(15);
    trainer.press(16); // 192 W
    run(5);
    EXPECT_EQ(16, resistance.wanted()) << "first it looks at the watts there";
    run(20);
    EXPECT_EQ(12, resistance.wanted());
    trainer.press(7);
    run(60);
    EXPECT_EQ(12, resistance.wanted());
    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
}

TEST_F(MobeatzPowerGuidanceTest, LoweringComesWithTheNewPaceAlsoWhileThePersonStillSetsMore) {
    beginAt(8, 156);
    run(15);
    ASSERT_EQ(12, resistance.wanted());
    trainer.press(10);
    run(2);
    trainer.press(11);
    trainer.cadence = 85; // 208 W, level 7 are 157 W
    run(4);
    EXPECT_EQ(12, resistance.wanted()) << "it may be only some fast strokes";
    run(3);
    EXPECT_EQ(7, resistance.wanted());
}

TEST_F(MobeatzPowerGuidanceTest, WhatFitsByItselfIsNoLongerWanted) {
    beginAt(8, 156);
    run(15);
    ASSERT_EQ(12, resistance.wanted());
    trainer.cadence = 78; // 156 W
    run(8);
    EXPECT_EQ(8, resistance.wanted());
    trainer.cadence = 0;
    run(8);
    EXPECT_EQ(8, resistance.wanted()) << "nobody pedals";
}

TEST_F(MobeatzPowerGuidanceTest, TheWantedLevelIsNeverAboveTheHighestOne) {
    control.setMaximumLevel(10);
    beginAt(8, 190);
    run(15);
    EXPECT_EQ(10, resistance.wanted());
    trainer.press(13);
    run(20);
    EXPECT_EQ(10, resistance.wanted()) << "also when the person goes there";
    EXPECT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
    control.stop();
    run(2);
    EXPECT_TRUE(control.start()) << qPrintable(control.refusal());
    run(2);
    EXPECT_EQ(10, resistance.wanted());
}

TEST_F(MobeatzPowerGuidanceTest, OnAnUnknownTrainerItIsOneLevelAfterTheOther) {
    trainer.takesLevels = false;
    control.setTarget(156);
    run(2);
    ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
    run(60);
    EXPECT_EQ(9, resistance.wanted());
    trainer.press(9);
    run(15);
    EXPECT_EQ(10, resistance.wanted());
}

TEST_F(MobeatzPowerGuidanceTest, TheWantedLevelDoesNotFlickerWithAnUnevenPerson) {
    beginAt(8, 160);
    QSignalSpy changes(&resistance, &ResistanceControl::wantedChanged);
    const double cadences[] = {60, 62, 59, 57, 61, 63, 60, 58};
    for (int i = 0; i < 120; i++) {
        trainer.cadence = cadences[i % 8];
        run(1);
    }
    EXPECT_LE(changes.count(), 2);
}

TEST_F(MobeatzPowerGuidanceTest, ATrainerThatTakesLevelsIsOnlyToldWhenThePersonWantsIt) {
    learn();
    trainer.press(8);
    control.setTarget(156);
    resistance.setGuides(true);
    run(20);
    begin();
    run(20);
    EXPECT_EQ(12, resistance.wanted());
    EXPECT_TRUE(sent().isEmpty());
    trainer.press(12);
    run(20);
    EXPECT_EQ(Control::Active, control.state());
}

} // namespace
