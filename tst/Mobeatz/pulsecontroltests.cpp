#include "devices/horizontreadmill/horizontreadmill.h"
#include "driveraccess.h"
#include "pulsetraining.h"

#include <QSignalSpy>

namespace {

class MobeatzPulseControlTest : public PulseTraining {};

TEST_F(MobeatzPulseControlTest, IsOffUntilThePersonSwitchesItOn) {
    run(300, 100);
    EXPECT_EQ(Control::Off, control.state());
    EXPECT_TRUE(sent().isEmpty());
    EXPECT_EQ(ResistanceControl::Nobody, resistance.owner());

    EXPECT_TRUE(control.start());
    EXPECT_EQ(Control::Active, control.state());
    EXPECT_EQ(PulseEvent::Started, last());
    run(60, 100);
    EXPECT_EQ(7, resistance.level());
}

TEST_F(MobeatzPulseControlTest, IsOffAfterARestartAndRemembersOnlyTheNumbers) {
    control.setInterval(25);
    begin();
    PulseControl restarted;
    ResistanceControl other;
    restarted.connectTo(&other);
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

TEST_F(MobeatzPulseControlTest, RaisesOneLevelAtATimeWithTheIntervalBetween) {
    control.setInterval(20);
    begin(100);
    int level = 6, before = 0;
    for (int second = 1; second <= 200; second++) {
        run(1, 100);
        for (const int next : sent()) {
            EXPECT_EQ(level + 1, next);
            EXPECT_GE(second - before, 20);
            level = next;
            before = second;
        }
    }
    EXPECT_GE(level, 8);
}

TEST_F(MobeatzPulseControlTest, LowersOneLevelAtATimeWithTheIntervalBetweenDownToTheFirst) {
    trainer.press(4);
    begin(150);
    int level = 4, before = 0;
    for (int second = 1; second <= 200; second++) {
        run(1, 150);
        for (const int next : sent()) {
            EXPECT_EQ(level - 1, next);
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
    begin(186);
    for (int heart = 190; heart > 182; heart--)
        run(12, heart); // falls 5 bpm a minute
    EXPECT_EQ((QList<int>{5, 4, 3}), sent());
    EXPECT_EQ(PulseEvent::Lowered, last());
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
    EXPECT_EQ(QList<int>{5}, sent()) << "goes on from the level of the person";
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
        EXPECT_GE(sent().size(), 2) << delay;
        control.stop();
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
    for (int kind = PulseEvent::Started; kind <= PulseEvent::SwitchedOff; kind++) {
        const PulseEvent event{312, PulseEvent::Kind(kind), 8, 118, 130, 10};
        EXPECT_EQ(kind, PulseEvent::fromString(event.toString()).kind);
        EXPECT_NE(PulseEvent().text(), event.text());
    }
    EXPECT_EQ(PulseEvent::Unknown, PulseEvent::fromString(QStringLiteral("3 later 1 2 3 4")).kind);
}

} // namespace
