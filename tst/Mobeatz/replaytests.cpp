#include "plantraining.h"
#include "replay.h"

#include <cmath>

namespace {

const double missing = std::nan("");

/** A course of levels: {seconds, level} one after the other. */
QVector<double> course(const QVector<QPair<int, double>> &stretches) {
    QVector<double> all;
    for (const auto &stretch : stretches)
        all += QVector<double>(stretch.first, stretch.second);
    return all;
}

/** "300x6 120x14" */
std::string text(const QVector<PlanSection> &sections) {
    QStringList parts;
    for (const PlanSection &section : sections)
        parts << QString("%1x%2").arg(section.seconds).arg(section.value);
    return parts.join(' ').toStdString();
}
std::string sectionsOf(const QVector<QPair<int, double>> &stretches) { return text(Replay::sections(course(stretches))); }

} // namespace

TEST(MobeatzReplaySectionsTest, EveryLevelThatWasHeldIsASection) {
    EXPECT_EQ("300x6 120x14 30x7 30x14 300x5", sectionsOf({{300, 6}, {120, 14}, {30, 7}, {30, 14}, {300, 5}}));
    EXPECT_EQ(PlanSection::Resistance, Replay::sections(course({{60, 6}})).constFirst().kind);
}

TEST(MobeatzReplaySectionsTest, AShortChangeAndBackDisappears) {
    EXPECT_EQ("304x6", sectionsOf({{100, 6}, {4, 9}, {200, 6}}));
    // Again and again, as from a trainer whose report flickers
    QVector<QPair<int, double>> flicker;
    for (int i = 0; i < 100; i++)
        flicker << qMakePair(4, 6.) << qMakePair(2, 7.);
    EXPECT_EQ("600x6", sectionsOf(flicker));
}

TEST(MobeatzReplaySectionsTest, TheLevelsOnTheWayToAnotherOneBelongToTheirNeighbours) {
    const QVector<PlanSection> sections =
        Replay::sections(course({{120, 6}, {1, 7}, {1, 8}, {1, 9}, {1, 10}, {1, 11}, {1, 12}, {1, 13}, {120, 14}}));
    ASSERT_EQ(2, sections.size()) << text(sections);
    EXPECT_EQ(6, sections.at(0).value);
    EXPECT_EQ(14, sections.at(1).value);
    EXPECT_NEAR(123, sections.at(0).seconds, 4);
    EXPECT_EQ(247, sections.at(0).seconds + sections.at(1).seconds);
}

TEST(MobeatzReplaySectionsTest, ASlowRiseBecomesStepsThatAreLongEnough) {
    QVector<QPair<int, double>> rise;
    for (int level = 1; level <= 30; level++)
        rise << qMakePair(7, double(level));
    const QVector<PlanSection> sections = Replay::sections(course(rise));
    EXPECT_GE(sections.size(), 5) << text(sections);
    int seconds = 0, before = 0;
    for (const PlanSection &section : sections) {
        EXPECT_GE(section.seconds, Replay::shortestSection) << text(sections);
        EXPECT_GT(section.value, before) << text(sections);
        before = section.value;
        seconds += section.seconds;
    }
    EXPECT_EQ(210, seconds);
}

TEST(MobeatzReplaySectionsTest, ASecondWithoutALevelKeepsTheOneBefore) {
    EXPECT_EQ("60x6 60x8", sectionsOf({{10, missing}, {20, 6}, {30, missing}, {40, 8}, {20, missing}}));
    EXPECT_EQ("", sectionsOf({{600, missing}}));
}

TEST(MobeatzReplaySectionsTest, AVeryShortTrainingIsOneSection) { EXPECT_EQ("9x6", sectionsOf({{6, 6}, {3, 8}})); }
