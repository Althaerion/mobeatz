#include "Tools/testsettings.h"
#include "training.h"
#include "trainingfiles.h"

#include <QTemporaryDir>
#include <cmath>
#include <gtest/gtest.h>

namespace {

const QDateTime evening(QDate(2026, 12, 21), QTime(18, 30));

class MobeatzTrainingTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTraining")};
    QTemporaryDir folder;
    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
    }
    Training written(int seconds, const std::function<TrainingSecond(int)> &second = {}) {
        return Training::read(writeTraining(folder.filePath("a.fit"), trainingLines(evening, seconds, second)));
    }
};

TEST_F(MobeatzTrainingTest, ReadsTheCoursesOfTheFile) {
    const Training training = written(600, [](int i) {
        return TrainingSecond{100.0 + i / 10, 90.0 + i / 20, 60, i < 300 ? 6.0 : 14.0};
    });
    ASSERT_EQ(600, training.power.size());
    EXPECT_EQ(evening, training.info.start);
    EXPECT_EQ(600, training.info.seconds);
    EXPECT_EQ(100, training.power.at(0));
    EXPECT_EQ(159, training.power.at(599));
    EXPECT_EQ(119, training.heart.at(599));
    EXPECT_EQ(60, training.cadence.at(10));
    EXPECT_EQ(6, training.resistance.at(299));
    EXPECT_EQ(14, training.resistance.at(300));
}

TEST_F(MobeatzTrainingTest, TellsMissingValuesFromMeasuredOnes) {
    const Training training = written(100, [](int i) {
        TrainingSecond now;
        if (i < 10)
            now.heart = 0; // the belt is not there yet
        if (i >= 50)
            now.power = 0; // the drivers write 0 when the trainer sends no power
        return now;
    });
    EXPECT_TRUE(std::isnan(training.heart.at(9)));
    EXPECT_EQ(120, training.heart.at(10));
    EXPECT_TRUE(std::isnan(training.power.at(50)));
    EXPECT_EQ(100, training.info.averagePower);
    EXPECT_EQ(120, training.info.averageHeart);
    EXPECT_DOUBLE_EQ(100.0 / 120, training.info.efficiency());
}

TEST_F(MobeatzTrainingTest, HasNoEfficiencyWithoutPulse) {
    const Training training = written(100, [](int) { return TrainingSecond{100, 0, 60, 6}; });
    EXPECT_TRUE(std::isnan(training.info.averageHeart));
    EXPECT_TRUE(std::isnan(training.info.efficiency()));
}

TEST_F(MobeatzTrainingTest, IsTheSameTrainingInEveryExport) {
    const QList<SessionLine> lines = trainingLines(evening, 300);
    const QString first = Training::read(writeTraining(folder.filePath("a.fit"), lines)).info.id;
    const QString shorter = Training::read(writeTraining(folder.filePath("b.fit"), lines.mid(0, 100))).info.id;
    const QString other =
        Training::read(writeTraining(folder.filePath("c.fit"), trainingLines(evening.addSecs(900), 300))).info.id;
    EXPECT_FALSE(first.isEmpty());
    EXPECT_EQ(first, shorter);
    EXPECT_NE(first, other);
}

TEST_F(MobeatzTrainingTest, ReadsNothingFromABrokenFile) {
    const QString file = writeTraining(folder.filePath("a.fit"), trainingLines(evening, 300));
    QFile(file).resize(QFileInfo(file).size() / 2);
    EXPECT_FALSE(Training::read(file).isValid());
    EXPECT_FALSE(Training::read(folder.filePath("missing.fit")).isValid());
}

TEST_F(MobeatzTrainingTest, CountsTheTimePerZoneWithItsOwnLimits) {
    Training training = written(100, [](int i) { return TrainingSecond{100, i < 10 ? 0 : i < 40 ? 100.0 : 150.0, 60, 6}; });
    training.info.zoneLimits = {90, 110, 130, 145, 160};
    EXPECT_EQ(30, training.zoneSeconds(1));
    EXPECT_EQ(0, training.zoneSeconds(3));
    EXPECT_EQ(60, training.zoneSeconds(4));
    training.info.zoneLimits = {90, 110, 130, 151, 160};
    EXPECT_EQ(60, training.zoneSeconds(3));
}

} // namespace
