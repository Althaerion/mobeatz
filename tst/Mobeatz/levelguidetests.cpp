#include "levelguide.h"
#include "pulsetraining.h"

namespace {

/** When the person hears which level to set. She is on level 6 of a trainer that takes none. */
class MobeatzLevelGuideTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzLevelGuide")};
    PulseTrainer trainer;
    ResistanceControl resistance;
    LevelGuide guide;
    QStringList heard; // "4 6-9": in this second, from level 6 to 9
    qint64 now = 0;
    bool urgent = false; // the pulse is too high
    PowerControl::Pace pace = PowerControl::Even;

    MobeatzLevelGuideTest() {
        settings.qsettings.clear();
        settings.activate();
        trainer.takesLevels = false;
        QObject::connect(&guide, &LevelGuide::due, [this](int from, int to) {
            heard.append(QStringLiteral("%1 %2-%3").arg(now / 1000).arg(from).arg(to));
        });
        tick();
        resistance.allow(ResistanceControl::Power);
        want(6);
    }
    void tick() {
        resistance.update(&trainer, now);
        guide.update(resistance, now, urgent, pace);
    }
    void run(int seconds) {
        for (int i = 0; i < seconds * 5; i++) {
            now += 200;
            tick();
        }
    }
    void want(int level) { resistance.request(ResistanceControl::Power, level); }
    std::string take() {
        const QStringList all = heard;
        heard.clear();
        return all.join(QStringLiteral(", ")).toStdString();
    }
};

TEST_F(MobeatzLevelGuideTest, ARaiseIsSaidOnceItLastsAndOnceMoreWhenNothingHappens) {
    run(10);
    EXPECT_EQ("", take());
    want(9);
    run(3);
    EXPECT_EQ("", take());
    run(17);
    EXPECT_EQ("14 6-9", take());
    run(10);
    EXPECT_EQ("34 6-9", take());
    run(600);
    EXPECT_EQ("", take()) << "she has heard it";
}

TEST_F(MobeatzLevelGuideTest, WhatIsOverSoonIsNotSaid) {
    want(8);
    run(3);
    want(6);
    run(60);
    EXPECT_EQ("", take());
    for (const int level : {8, 10, 12}) {
        want(level);
        run(2);
    }
    run(5);
    EXPECT_EQ("71 6-12", take()) << "only the last one";
}

TEST_F(MobeatzLevelGuideTest, LoweringIsSaidAtOnce) {
    run(1);
    want(3);
    tick();
    EXPECT_EQ("1 6-3", take());
    run(1);
    want(1); // she needs even less, but the voice still speaks
    run(1);
    EXPECT_EQ("", take());
    run(3);
    EXPECT_EQ("5 6-1", take());
}

TEST_F(MobeatzLevelGuideTest, IsSilentWhileThePersonSetsTheLevel) {
    want(12);
    run(5);
    EXPECT_EQ("4 6-12", take());
    for (const int level : {7, 9, 10, 12}) {
        trainer.press(level);
        run(3);
    }
    run(60);
    EXPECT_EQ("", take());
}

TEST_F(MobeatzLevelGuideTest, AnotherLevelThanSaidIsHerChoice) {
    want(9);
    run(5);
    take();
    trainer.press(8);
    run(120);
    EXPECT_EQ(9, resistance.wanted());
    EXPECT_EQ("", take());
}

TEST_F(MobeatzLevelGuideTest, TheSameAgainAndAgainIsNotSaidAgainAndAgain) {
    for (int i = 0; i < 6; i++) { // at the edge of the window
        want(7);
        run(8);
        want(6);
        run(8);
    }
    EXPECT_EQ("4 6-7", take());
    run(120);
    want(7);
    run(5);
    EXPECT_NE("", take()) << "long ago";
}

TEST_F(MobeatzLevelGuideTest, WhileThePulseIsTooHighALowerLevelIsSaidAgain) {
    urgent = true;
    run(1);
    want(3);
    run(205);
    EXPECT_EQ("1 6-3, 21 6-3, 111 6-3, 201 6-3", take()) << "nothing happens";
    trainer.press(4);
    run(20);
    EXPECT_EQ("216 4-3", take()) << "she has stopped before it";
    urgent = false;
    run(300);
    EXPECT_EQ("", take());
}

TEST_F(MobeatzLevelGuideTest, MuchLowerThanSaidIsSaidToo) {
    run(10);
    want(5);
    run(1);
    want(2);
    run(9);
    EXPECT_EQ("10 6-5, 14 6-2", take());
}

TEST_F(MobeatzLevelGuideTest, OneLevelTooFarOnTheWayUpIsNoReasonToTalk) {
    want(9);
    run(5);
    EXPECT_EQ("4 6-9", take());
    trainer.press(10);
    run(1);
    want(9);
    run(2);
    want(10);
    run(20);
    EXPECT_EQ("", take());
}

TEST_F(MobeatzLevelGuideTest, ARaiseWaitsUntilAnotherSentenceIsOver) {
    want(9);
    run(3);
    guide.otherSpeaks();
    run(4);
    EXPECT_EQ("", take());
    run(2);
    EXPECT_EQ("8 6-9", take());
    want(3);
    guide.otherSpeaks();
    run(5);
    EXPECT_EQ("9 6-3", take()) << "lowering does not wait";
}

TEST_F(MobeatzLevelGuideTest, NothingIsSaidUntilThePaceIsEvenAndThenAtOnce) {
    want(9);
    pace = PowerControl::Changing;
    run(30);
    EXPECT_EQ("", take());
    want(10);
    pace = PowerControl::New;
    run(15);
    EXPECT_EQ("30 6-10", take()) << "also up, and only once";
}

TEST_F(MobeatzLevelGuideTest, TheLevelForANewPaceIsSaidAlsoWhenItIsTheSameAsSomeTimeAgo) {
    run(1);
    want(9);
    run(6);
    EXPECT_EQ("5 6-9", take());
    want(6);
    run(30);
    want(9);
    pace = PowerControl::New;
    run(5);
    EXPECT_EQ("37 6-9", take());
}

TEST_F(MobeatzLevelGuideTest, SaysNothingWhenTheAppSetsTheLevelOrTheRegulationHasEnded) {
    want(9);
    run(2);
    resistance.allow(ResistanceControl::Nobody);
    run(60);
    trainer.takesLevels = true;
    run(1);
    resistance.allow(ResistanceControl::Power);
    want(12);
    run(60);
    EXPECT_EQ("", take());
}

} // namespace
