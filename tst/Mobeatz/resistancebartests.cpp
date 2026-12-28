#include "resistancebar.h"
#include "pulsetraining.h"

#include <QSignalSpy>
#include <gtest/gtest.h>

namespace {

using Owner = ResistanceControl;

/** The bar with the control by the pulse, as in the app. The trainer is on level 6. */
class MobeatzResistanceBarTest : public PulseTraining {
  protected:
    ResistanceBar bar{&resistance, {&control}};

    MobeatzResistanceBarTest() { seconds(3); }
    void seconds(int count) {
        for (int i = 0; i < count; i++) {
            run(1, 110);
            bar.update(&trainer);
        }
    }
    QStringList modes() const {
        QStringList all;
        for (const QVariant &mode : bar.modes())
            all << mode.toMap()["id"].toString() + "=" + mode.toMap()["name"].toString();
        return all;
    }
};

TEST_F(MobeatzResistanceBarTest, OneTapIsOneLevelByHand) {
    EXPECT_TRUE(bar.offered());
    EXPECT_EQ("hand", bar.mode());
    EXPECT_EQ(6, bar.level());
    EXPECT_EQ("Du stellst die Stufe", bar.status());
    trainer.delay = 3;
    for (int i = 0; i < 3; i++)
        bar.step(1);
    EXPECT_EQ((QList<int>{7, 8, 9}), sent());
    EXPECT_EQ(9, bar.level()) << "what the person wants, not yet reported";
    EXPECT_EQ("Stufe 9 wird eingestellt", bar.status());
    EXPECT_FALSE(bar.warning());
    seconds(15);
    EXPECT_EQ(9, bar.level());
    EXPECT_EQ("Du stellst die Stufe", bar.status());
    trainer.press(4); // at the trainer
    seconds(5);
    EXPECT_EQ(4, bar.level());
    bar.step(-1);
    EXPECT_EQ(QList<int>{3}, sent());
}

TEST_F(MobeatzResistanceBarTest, StaysBetweenLevelOneAndTheHighestOne) {
    resistance.setMaximumLevel(7);
    EXPECT_EQ("max. 7", bar.action());
    EXPECT_FALSE(bar.act()) << "opens the page";
    bar.step(1);
    seconds(5);
    EXPECT_EQ("Höchststufe erreicht", bar.status());
    EXPECT_FALSE(bar.canRaise());
    bar.step(1);
    EXPECT_EQ(QList<int>{7}, sent());
    trainer.press(1);
    seconds(5);
    EXPECT_FALSE(bar.canLower());
    bar.step(-1);
    EXPECT_EQ(QList<int>{}, sent());
}

TEST_F(MobeatzResistanceBarTest, TellsThatTheTrainerDoesNotAnswer) {
    trainer.obeys = false;
    bar.step(1);
    seconds(13);
    EXPECT_EQ("Der Trainer nimmt Stufe 7 nicht an", bar.status());
    EXPECT_TRUE(bar.warning());
    EXPECT_EQ(6, bar.level());
}

TEST_F(MobeatzResistanceBarTest, TellsThatTheTrainerTakesNoLevelsAtAll) {
    trainer.takesLevels = false; // found out after the connection
    seconds(1);
    const QString sentence = QStringLiteral("Dieser Trainer nimmt über Bluetooth keine Stufen an. Stell sie am Gerät.");
    EXPECT_TRUE(bar.offered());
    EXPECT_EQ(sentence, bar.status());
    EXPECT_TRUE(bar.warning());
    EXPECT_EQ(6, bar.level()) << "it still reports it";
    EXPECT_FALSE(bar.canLower());
    EXPECT_FALSE(bar.canRaise());
    EXPECT_EQ("max. –", bar.action()) << "as on its page, not a level that nobody has";
    bar.step(1);
    EXPECT_EQ(QList<int>{}, sent());
    bar.choose("pulse");
    EXPECT_EQ("", control.refusal()) << "it says them";
    trainer.online = false;
    seconds(1);
    EXPECT_EQ("Keine Verbindung zum Trainer", bar.status());
}

TEST_F(MobeatzResistanceBarTest, ShowsTheRegulationWithTargetAndButton) {
    EXPECT_EQ(QStringList({"hand=Hand", "pulse=Puls"}), modes());
    bar.choose("pulse");
    EXPECT_EQ("pulse", bar.mode());
    EXPECT_EQ(PulseControl::Off, control.state()) << "only the button starts it";
    EXPECT_EQ("Aus", bar.status());
    EXPECT_EQ("Start", bar.action());
    EXPECT_FALSE(bar.act()) << "opens its page, with what to know before";
    EXPECT_EQ(130, bar.target());
    EXPECT_EQ("bpm", bar.unit());
    bar.changeTarget(-1);
    EXPECT_EQ(129, control.target());

    ASSERT_TRUE(control.start());
    EXPECT_EQ("Stopp", bar.action());
    EXPECT_EQ("Beobachtet den Puls", bar.status());
    EXPECT_TRUE(bar.act());
    EXPECT_EQ(PulseControl::Off, control.state());
    EXPECT_EQ("pulse", bar.mode());
}

TEST_F(MobeatzResistanceBarTest, TheHandPausesTheRegulationAndOneTapLetsItGoOn) {
    ASSERT_TRUE(control.start());
    EXPECT_EQ("pulse", bar.mode()) << "also when it was started on its page";
    seconds(3);
    sent();
    trainer.delay = 3;
    bar.step(1);
    bar.step(1);
    EXPECT_EQ((QList<int>{7, 8}), sent());
    EXPECT_EQ(PulseControl::Paused, control.state());
    EXPECT_EQ(Owner::Hand, resistance.owner());
    EXPECT_EQ("Pausiert: Stufe 7 von Hand gewählt", bar.status());
    EXPECT_EQ("Weiter", bar.action());
    seconds(1); // the trainer still reports 6
    EXPECT_TRUE(bar.act());
    EXPECT_EQ(PulseControl::Active, control.state());
    EXPECT_EQ(Owner::HeartRate, resistance.owner());
    EXPECT_EQ(QList<int>{8}, sent()) << "from the level of the person";
}

TEST_F(MobeatzResistanceBarTest, TheHandInsteadOfTheRegulationEndsIt) {
    ASSERT_TRUE(control.start());
    sent();
    bar.choose("hand");
    EXPECT_EQ(PulseControl::Off, control.state());
    EXPECT_EQ("hand", bar.mode());
    EXPECT_EQ(QList<int>{}, sent());
}

TEST_F(MobeatzResistanceBarTest, ASwitchedOffFunctionIsNotToBeSeen) {
    bar.choose("pulse");
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), false);
    settings.qsettings.sync();
    seconds(1);
    EXPECT_EQ(QStringList("hand=Hand"), modes());
    EXPECT_EQ("hand", bar.mode());
    EXPECT_EQ(0, bar.target());
}

TEST_F(MobeatzResistanceBarTest, APlanGivesWayToTheHandAndCanGoOn) {
    resistance.allow(Owner::Plan);
    resistance.request(Owner::Plan, 9);
    EXPECT_EQ("plan", bar.mode());
    seconds(5);
    EXPECT_EQ("Die Vorgabe stellt die Stufe", bar.status());
    bar.step(-1);
    EXPECT_EQ("plan", bar.mode());
    EXPECT_EQ("Vorgabe pausiert bis zum nächsten Abschnitt", bar.status());
    EXPECT_EQ("Weiter", bar.action());
    EXPECT_TRUE(bar.act());
    EXPECT_EQ(Owner::Plan, resistance.owner());
    bar.choose("hand");
    EXPECT_EQ(Owner::Nobody, resistance.owner());
    EXPECT_EQ("hand", bar.mode());
}

TEST_F(MobeatzResistanceBarTest, StaysInAGapAndOffersToGoOnAfterIt) {
    resistance.allow(Owner::Plan);
    trainer.online = false;
    seconds(1);
    EXPECT_TRUE(bar.offered()) << "the views do not jump";
    EXPECT_EQ("Keine Verbindung zum Trainer", bar.status());
    EXPECT_FALSE(bar.canLower() || bar.canRaise() || bar.canAct());
    trainer.online = true;
    seconds(2);
    EXPECT_EQ("Vorgabe stellt seit der Unterbrechung nicht mehr", bar.status());
    EXPECT_TRUE(bar.act());
    EXPECT_EQ(Owner::Plan, resistance.owner());
}

// ---- The app says the level, the person sets it (Halbautomatik)

TEST_F(MobeatzResistanceBarTest, ShowsTheWantedLevelOnATrainerThatTakesNone) {
    trainer.takesLevels = false;
    trainer.sends = PulseTrainer::OfTheLevel;
    bar.choose("pulse");
    seconds(10);
    EXPECT_EQ("Aus. Sie sagt die Stufe an, du stellst sie", bar.status()) << "not that the trainer takes none";
    EXPECT_FALSE(bar.warning());
    EXPECT_FALSE(bar.guiding());
    EXPECT_EQ("Start", bar.action());
    ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
    EXPECT_TRUE(bar.guiding());
    EXPECT_EQ(6, bar.wanted());
    EXPECT_EQ("passt", bar.missing());
    QSignalSpy changes(&bar, &ResistanceBar::changed);
    seconds(60);
    EXPECT_GE(changes.count(), 1);
    EXPECT_EQ(7, bar.wanted());
    EXPECT_EQ("noch +1", bar.missing());
    EXPECT_FALSE(bar.lowering());
    EXPECT_FALSE(bar.warning());
    EXPECT_EQ("Puls noch zu niedrig, lernt noch", bar.status());
    trainer.press(9); // on her way back
    seconds(1);
    EXPECT_EQ(9, bar.level());
    EXPECT_EQ("noch −2", bar.missing());
    EXPECT_TRUE(bar.lowering());
    bar.step(1);
    EXPECT_EQ(PulseControl::Active, control.state());
    EXPECT_TRUE(bar.act());
    EXPECT_FALSE(bar.guiding());
    EXPECT_EQ(0, bar.wanted());
    bar.choose("hand");
    EXPECT_EQ("Dieser Trainer nimmt über Bluetooth keine Stufen an. Stell sie am Gerät.", bar.status());
    EXPECT_EQ(QList<int>{}, sent());
}

} // namespace
