#include "trainingfigures.h"

#include <cmath>
#include <functional>
#include <gtest/gtest.h>

namespace {

const double missing = std::numeric_limits<double>::quiet_NaN();

QVector<double> course(int seconds, const std::function<double(int)> &value) {
    QVector<double> course;
    for (int i = 0; i < seconds; i++)
        course.append(value(i));
    return course;
}

// 10 minutes with 100 W, then 10 with 160 W. The pulse follows half a minute later, from 120 to 140 bpm
Training step() {
    Training training;
    training.power = course(1200, [](int s) { return s < 600 ? 100 : 160; });
    training.heart = course(1200, [](int s) { return s < 630 ? 120 : 140; });
    training.info.zoneLimits = {90, 110, 130, 150, 170};
    return training;
}

} // namespace

TEST(MobeatzTrainingFiguresTest, FindsTheBestMinutes) {
    const TrainingFigures figures = TrainingFigures::of(step());
    EXPECT_DOUBLE_EQ(160, figures.best5);
    EXPECT_DOUBLE_EQ(130, figures.best20); // 10 minutes each
    // the 300 seconds from 450 on: 150 with 100 W, 150 with 200 W, all others are lower
    const auto peak = course(1200, [](int s) { return s >= 600 && s < 750 ? 200 : 100; });
    EXPECT_DOUBLE_EQ(150, TrainingFigures::best(peak, 300));
}

TEST(MobeatzTrainingFiguresTest, HasNoBestMinutesOfAShorterTraining) {
    Training training = step();
    training.power.resize(1199);
    EXPECT_TRUE(std::isnan(TrainingFigures::of(training).best20));
}

TEST(MobeatzTrainingFiguresTest, DoesNotTakeAFewMeasuredSecondsForTheBestMinutes) {
    // 200 W are measured in one of ten seconds only, 100 W in all of them
    const auto gaps = course(1200, [](int s) { return s < 600 ? (s % 10 ? missing : 200) : 100; });
    // 30 seconds without a value are allowed: 33 seconds of the gaps, 3 of them with 200 W
    EXPECT_NEAR(27300 / 270.0, TrainingFigures::best(gaps, 300), 1e-9);
}

TEST(MobeatzTrainingFiguresTest, TellsThePowerAtAPulseByTheMinuteBefore) {
    const TrainingFigures figures = TrainingFigures::of(step());
    // Seconds 300 to 599: 100 W. In 600 to 629 the minute has 1 to 30 seconds with 160 W: 101, 102 ... 130 W
    EXPECT_NEAR((300 * 100 + 30 * 115.5) / 330, figures.powerAt(120), 1e-9); // 101.41
    // Seconds 630 to 658: 131 to 159 W, then 541 seconds with 160 W
    EXPECT_NEAR((29 * 145 + 541 * 160) / 570.0, figures.powerAt(140), 1e-9); // 159.24
    EXPECT_NEAR(figures.powerAt(120), figures.powerAt(123), 1e-9);
    EXPECT_TRUE(std::isnan(figures.powerAt(124)));
}

TEST(MobeatzTrainingFiguresTest, NeedsTwoMinutesAtAPulse) {
    Training training = step();
    training.heart = course(1200, [](int s) { return s >= 700 && s < 819 ? 130 : 150; });
    EXPECT_TRUE(std::isnan(TrainingFigures::of(training).powerAt(130)));
    training.heart[819] = 130;
    EXPECT_DOUBLE_EQ(160, TrainingFigures::of(training).powerAt(130));
}

TEST(MobeatzTrainingFiguresTest, AveragesTheZonesOverTheTimeWithAPulse) {
    Training training = step();
    for (int i = 0; i < 200; i++)
        training.heart[i] = missing;
    const TrainingFigures figures = TrainingFigures::of(training);
    EXPECT_EQ(QVector<int>({0, 430, 570, 0, 0}), figures.zoneSeconds);
    EXPECT_NEAR(2.57, figures.averageZone(), 1e-9); // (2 * 430 + 3 * 570) / 1000
    training.heart.fill(missing);
    EXPECT_TRUE(std::isnan(TrainingFigures::of(training).averageZone()));
}

TEST(MobeatzTrainingFiguresTest, ScalesAllWatts) {
    TrainingFigures figures = TrainingFigures::of(step());
    const double before = figures.powerAt(120);
    figures.scale(0.5);
    EXPECT_DOUBLE_EQ(80, figures.best5);
    EXPECT_DOUBLE_EQ(65, figures.best20);
    EXPECT_NEAR(before / 2, figures.powerAt(120), 1e-9);
}

TEST(MobeatzTrainingFiguresTest, ComesBackFromItsText) {
    Training training = step();
    training.power.resize(900);
    training.heart.resize(900);
    const TrainingFigures figures = TrainingFigures::of(training);
    const TrainingFigures again = TrainingFigures::fromString(figures.toString());
    EXPECT_EQ(figures.zoneSeconds, again.zoneSeconds);
    EXPECT_DOUBLE_EQ(160, again.best5);
    EXPECT_TRUE(std::isnan(again.best20));
    EXPECT_NEAR(figures.powerAt(140), again.powerAt(140), 0.01);
}

TEST(MobeatzTrainingFiguresTest, KeepsWhatThePulsePowerCurveTells) {
    // 120 W, 180 W and so on, 125 and 143 bpm at the same time, 5 bpm more in the second half
    Training training;
    training.power = course(2700, [](int s) { return s / 240 % 2 ? 180 : 120; });
    training.heart = course(2700, [](int s) { return (s / 240 % 2 ? 143 : 125) + (s < 1500 ? 0 : 5); });
    TrainingFigures figures = TrainingFigures::of(training);
    const PulsePower curve(training);
    EXPECT_GT(figures.efficiencyDrop, 2);
    EXPECT_DOUBLE_EQ(curve.drop(), figures.efficiencyDrop);
    EXPECT_NEAR(curve.byPower().at(180), figures.pulseByPower.at(180), 1e-9);
    ASSERT_FALSE(std::isnan(figures.pulseByPower.at(180)));

    figures = TrainingFigures::fromString(figures.toString());
    EXPECT_NEAR(curve.drop(), figures.efficiencyDrop, 1e-9);
    EXPECT_NEAR(curve.byPower().at(180), figures.pulseByPower.at(180), 0.02);
    // Twice as many watts: the efficiency drops by as much, the pulse belongs to another power
    const double before = figures.pulseByPower.at(180);
    figures.scale(2);
    EXPECT_NEAR(curve.drop(), figures.efficiencyDrop, 1e-9);
    EXPECT_NEAR(before, figures.pulseByPower.at(360), 0.5);
    EXPECT_TRUE(std::isnan(figures.pulseByPower.at(180)));
}

TEST(MobeatzTrainingFiguresTest, SmoothsOverTheLastSeconds) {
    const QVector<double> smooth = TrainingFigures::smoothed({100, 200, missing, 300, 600}, 3);
    EXPECT_EQ(100, smooth[0]);
    EXPECT_EQ(150, smooth[1]);
    EXPECT_TRUE(std::isnan(smooth[2]));
    EXPECT_EQ(250, smooth[3]);
    EXPECT_EQ(450, smooth[4]);
}
