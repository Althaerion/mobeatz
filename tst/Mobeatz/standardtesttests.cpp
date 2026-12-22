#include "standardtest.h"

#include <functional>
#include <gtest/gtest.h>

namespace {

using StandardTest::Result;
using StandardTest::Run;

/** A test at level 12 without a flaw: 200 W, pulse 140 in the first and 146 in the second half. */
struct Sample {
    Run run;
    Training training;

    explicit Sample(int seconds = 1800) {
        run.level = 12;
        run.from = 300;
        run.to = 1500;
        run.driver = QStringLiteral("trainer");
        for (int second = 0; second < seconds; second++) {
            const bool inside = second >= 300 && second < 1500;
            training.power.append(inside ? 200 : 90);
            // Never quite even
            training.heart.append(inside ? (second < 900 ? 139 : 145) + second % 3 : 100);
            training.cadence.append(65);
            training.resistance.append(inside ? 12 : 7);
        }
    }
    void change(QVector<double> &course, int from, int seconds, double value) {
        for (int i = from; i < from + seconds; i++)
            course[i] = value;
    }
    Result result() {
        training.info.plan = run.toString();
        return Result::of(training);
    }
    std::string reason() { return result().reasons.join(QLatin1Char('|')).toStdString(); }
};

const double nothing = qQNaN();

} // namespace

TEST(MobeatzStandardTestTest, WarmsUpHoldsTheChosenLevelAndCoolsDown) {
    const TrainingPlan plan = StandardTest::plan(12);
    EXPECT_EQ(QString(), plan.error());
    EXPECT_EQ(QStringLiteral("Standardtest, Stufe 12"), plan.name);
    EXPECT_EQ((QVector<PlanSection>{{300, PlanSection::Resistance, 7},
                                    {1200, PlanSection::Resistance, 12},
                                    {300, PlanSection::Resistance, 7}}),
              plan.sections());
    EXPECT_EQ(1, StandardTest::plan(1).sections().first().value);
}

TEST(MobeatzStandardTestTest, IsKnownByTheIdOfItsVorgabe) {
    EXPECT_EQ(12, StandardTest::levelOf(StandardTest::plan(12).id));
    EXPECT_EQ(12, StandardTest::levelOf(Sample().run.toString()));
    for (const char *other : {"", "grundlage", "standardtest-", "standardtest-0", "standardtest-x", "standardtest-101"})
        EXPECT_EQ(0, StandardTest::levelOf(QLatin1String(other))) << other;
    EXPECT_EQ(0, Result::of(Training()).level);
}

TEST(MobeatzStandardTestTest, KeepsWhatItNeedsToKnowOfTheRun) {
    StandardTest::Run run = Sample().run;
    run.begin = 3;
    run.warmUpPause = 4;
    run.pause = 5;
    run.interrupted = true;
    run.levelReported = false;
    const StandardTest::Run read = StandardTest::Run::fromString(run.toString());
    EXPECT_EQ(12, read.level);
    EXPECT_EQ(3, read.begin);
    EXPECT_EQ(300, read.from);
    EXPECT_EQ(1500, read.to);
    EXPECT_EQ(4, read.warmUpPause);
    EXPECT_EQ(5, read.pause);
    EXPECT_TRUE(read.interrupted);
    EXPECT_FALSE(read.levelReported);
    EXPECT_EQ(QStringLiteral("trainer"), read.driver);
    EXPECT_TRUE(StandardTest::Run::fromString(Sample().run.toString()).levelReported);
}

TEST(MobeatzStandardTestTest, ScoresOnlyTheTwentyMinutes) {
    const Result result = Sample().result();
    EXPECT_EQ(QStringList(), result.reasons);
    EXPECT_EQ(12, result.level);
    EXPECT_TRUE(result.levelReported);
    EXPECT_DOUBLE_EQ(200, result.power);
    EXPECT_NEAR(143, result.heart, 0.01);
    EXPECT_NEAR(200 / 143.0, result.efficiency(), 0.001);
    EXPECT_NEAR(140, result.firstHeart, 0.01);
    EXPECT_NEAR(6, result.heartRise(), 0.01);
}

TEST(MobeatzStandardTestTest, DoesNotCountWhatWasStoppedEarly) {
    Sample warmingUp(200);
    warmingUp.run.from = warmingUp.run.to = -1;
    EXPECT_EQ("Der Test endete schon im Aufwärmen.", warmingUp.reason());
    Sample half(900);
    half.run.to = 900;
    EXPECT_EQ("Die Wertung endete nach 10:00 von 20:00 Minuten.", half.reason());
    // Without cooling down it still counts
    EXPECT_EQ("", Sample(1500).reason());
    Sample almost(1490);
    almost.run.to = 1490;
    EXPECT_EQ("", almost.reason());
}

TEST(MobeatzStandardTestTest, NeedsTheSameStart) {
    Sample skipped;
    skipped.run.from = 200;
    skipped.run.to = 1400;
    skipped.change(skipped.training.resistance, 200, 100, 12);
    EXPECT_EQ("Das Aufwärmen dauerte nur 3:20 statt 5:00 Minuten.", skipped.reason());
    Sample tired(2700);
    tired.run.begin = 900;
    tired.run.from = 1200;
    tired.run.to = 2400;
    for (int i = 300; i < 2700; i++) {
        tired.training.power[i] = 200;
        tired.training.heart[i] = 140 + i % 3;
        tired.training.resistance[i] = 12;
    }
    EXPECT_EQ("Vor dem Test hast du schon 15:00 Minuten trainiert.", tired.reason());
}

TEST(MobeatzStandardTestTest, AllowsOnlyShortPauses) {
    Sample test;
    test.run.pause = 30;
    test.run.warmUpPause = 120;
    EXPECT_EQ("", test.reason());
    test.run.pause = 65;
    EXPECT_EQ("Du hast während der Wertung 1:05 Minuten Pause gemacht.", test.reason());
    test.run.pause = 0;
    test.run.warmUpPause = 121;
    EXPECT_EQ("Du hast im Aufwärmen 2:01 Minuten Pause gemacht.", test.reason());
    Sample standing;
    standing.change(standing.training.cadence, 600, 40, 0);
    standing.change(standing.training.power, 600, 40, 0);
    EXPECT_EQ("Du hast während der Wertung 0:40 Minuten nicht getreten.", standing.reason());
    Sample broken;
    broken.run.interrupted = true;
    EXPECT_EQ("Die Verbindung zum Trainer war unterbrochen.", broken.reason());
}

TEST(MobeatzStandardTestTest, NeedsTheLevelToStay) {
    Sample test;
    test.change(test.training.resistance, 300, 60, 7); // by hand it takes a moment
    EXPECT_EQ("", test.reason());
    test.change(test.training.resistance, 900, 30, 10);
    EXPECT_EQ("Der Trainer stand 1:30 Minuten nicht auf Stufe 12.", test.reason());
}

TEST(MobeatzStandardTestTest, SaysWhenTheTrainerReportsNoLevel) {
    Sample silent;
    silent.change(silent.training.resistance, 0, 1800, nothing);
    EXPECT_EQ("", silent.reason());
    EXPECT_FALSE(silent.result().levelReported);
    Sample computed; // from the power, it goes up and down
    computed.change(computed.training.resistance, 600, 600, 17);
    computed.run.levelReported = false;
    EXPECT_EQ("", computed.reason());
    EXPECT_FALSE(computed.result().levelReported);
}

TEST(MobeatzStandardTestTest, NeedsPulseAndPower) {
    Sample test;
    test.change(test.training.heart, 600, 60, nothing);
    EXPECT_EQ("", test.reason());
    test.change(test.training.heart, 700, 5, nothing);
    EXPECT_EQ("Der Puls fehlte 1:05 Minuten.", test.reason());
    test.change(test.training.heart, 0, 1800, nothing);
    EXPECT_EQ("Es wurde kein Puls gemessen.", test.reason());
    Sample frozen; // QZ keeps the last value of a belt that is gone
    frozen.change(frozen.training.heart, 600, 301, 143);
    EXPECT_EQ("Der Puls stand 5:01 Minuten auf demselben Wert, vermutlich kam vom Pulsgurt nichts mehr.", frozen.reason());
    Sample powerless;
    powerless.change(powerless.training.power, 600, 90, nothing);
    EXPECT_EQ("Die Leistung fehlte 1:30 Minuten.", powerless.reason());
}

TEST(MobeatzStandardTestTest, DoesNotCountWithoutTheFileOrWhenExcluded) {
    Sample test;
    test.training.info.excluded = true;
    EXPECT_EQ("Du hast dieses Training vom Vergleich ausgeschlossen.", test.reason());
    Sample missing(0);
    EXPECT_EQ("Die Trainingsdatei fehlt oder ist beschädigt.", missing.reason());
}

TEST(MobeatzStandardTestTest, NeedsOneEvaluationForTheWholeScoredPart) {
    Sample test;
    test.training.info.modes = {{0, Evaluation::Automatic}, {200, Evaluation::PowerHalved}, {1600, Evaluation::RawValues}};
    EXPECT_EQ("", test.reason());
    test.training.info.modes = {{0, Evaluation::Automatic}, {800, Evaluation::PowerHalved}};
    EXPECT_EQ("Der Auswertungsmodus wurde während der Wertung geändert.", test.reason());
}

TEST(MobeatzStandardTestTest, ComparesOnlyUnderTheSameConditions) {
    Sample test;
    test.training.info.modes = {{0, Evaluation::Automatic}, {200, Evaluation::PowerHalved}};
    test.result();
    const TrainingInfo info = test.training.info;
    TrainingInfo other = info;
    const auto said = [&] { return StandardTest::difference(other, info).toStdString(); };
    other.modes = {{0, Evaluation::PowerHalved}};
    EXPECT_EQ("", said()) << "only the scored part matters";
    other.modes = {{0, Evaluation::Automatic}};
    EXPECT_EQ("Auswertung Automatik statt Watt halbiert", said());
    other = info;
    other.powerFactor = 0.5;
    EXPECT_EQ("Watt × 0,5 korrigiert statt unkorrigiert", said());
    other = info;
    StandardTest::Run run = test.run;
    run.level = 10;
    other.plan = run.toString();
    EXPECT_EQ("Stufe 10 statt 12", said());
    run = test.run;
    run.driver = QStringLiteral("other");
    other.plan = run.toString();
    EXPECT_EQ("anderer Trainer oder Treiber", said());
    other = info;
    other.device = QStringLiteral("laufband");
    EXPECT_EQ("anderes Gerät", said());
    other = info;
    other.simulated = true;
    EXPECT_EQ("simuliert", said());
    other = info;
    other.plan = QStringLiteral("grundlage");
    EXPECT_EQ("kein Standardtest", said());
}
