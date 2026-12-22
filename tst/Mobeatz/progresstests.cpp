#include "progress.h"

#include <gtest/gtest.h>

using namespace Progress;

namespace {

const QDateTime firstDay(QDate(2026, 11, 1), QTime(18, 0));

// zone: all the time in it
Entry entry(const char *kind, int minutes, int zone, const char *plan = "") {
    Entry entry;
    entry.info.kind = QLatin1String(kind);
    entry.info.seconds = minutes * 60;
    entry.info.plan = QLatin1String(plan);
    if (zone > 0)
        entry.figures.zoneSeconds[zone - 1] = minutes * 60;
    return entry;
}

// One value every ten days
QVector<Point> points(const QVector<double> &values) {
    QVector<Point> points;
    for (int i = 0; i < values.size(); i++)
        points.append({firstDay.addDays(10 * i), values.at(i)});
    return points;
}

std::string said(const QVector<double> &values) {
    return statement(QStringLiteral("Effizienz"), trend(points(values))).toStdString();
}

} // namespace

TEST(MobeatzProgressTest, ComparesTheSameKindWithASimilarDurationAndZone) {
    const Entry easy = entry("grundlage", 60, 2);
    EXPECT_TRUE(comparable(easy, entry("grundlage", 45, 2)));
    EXPECT_TRUE(comparable(entry("grundlage", 45, 2), easy));
    EXPECT_FALSE(comparable(easy, entry("grundlage", 44, 2)));
    EXPECT_TRUE(comparable(easy, entry("grundlage", 80, 2)));
    EXPECT_FALSE(comparable(easy, entry("grundlage", 81, 2)));
    EXPECT_FALSE(comparable(easy, entry("locker", 60, 2)));
    EXPECT_FALSE(comparable(easy, entry("grundlage", 60, 3)));
    Entry between = entry("grundlage", 60, 2);
    between.figures.zoneSeconds = {0, 1800, 1800, 0, 0}; // 2.5 on average
    EXPECT_TRUE(comparable(easy, between));
    between.figures.zoneSeconds = {0, 1740, 1860, 0, 0};
    EXPECT_FALSE(comparable(easy, between));
}

TEST(MobeatzProgressTest, TakesTheSameVorgabeForASimilarZone) {
    const Entry intervals = entry("intervall", 40, 3, "intervall-5x2");
    EXPECT_TRUE(comparable(intervals, entry("intervall", 40, 4, "intervall-5x2")));
    EXPECT_FALSE(comparable(intervals, entry("intervall", 40, 4, "anders")));
    EXPECT_TRUE(comparable(intervals, entry("intervall", 40, 3, "anders")));
    EXPECT_TRUE(comparable(intervals, entry("intervall", 40, 0, "intervall-5x2")));
    EXPECT_FALSE(comparable(intervals, entry("intervall", 40, 0))); // no pulse, no Vorgabe
}

TEST(MobeatzProgressTest, ComparesNothingWithoutAKindOrOnAnotherMachine) {
    EXPECT_FALSE(comparable(entry("", 60, 2), entry("", 60, 2)));
    Entry treadmill = entry("grundlage", 60, 2);
    treadmill.info.device = QStringLiteral("laufband");
    EXPECT_FALSE(comparable(entry("grundlage", 60, 2), treadmill));
}

TEST(MobeatzProgressTest, FindsSimilarTrainingsWithoutAKind) {
    // As comparable, but a Trainingsart that is not entered yet says nothing against it
    const Entry fresh = entry("", 60, 2);
    EXPECT_TRUE(similar(fresh, entry("grundlage", 60, 2)));
    EXPECT_TRUE(similar(entry("locker", 60, 2), fresh));
    EXPECT_TRUE(similar(fresh, entry("", 60, 2)));
    EXPECT_FALSE(similar(entry("locker", 60, 2), entry("grundlage", 60, 2)));
    EXPECT_FALSE(similar(fresh, entry("", 44, 2)));
    EXPECT_FALSE(similar(fresh, entry("", 60, 3)));
    EXPECT_FALSE(similar(entry("", 60, 0), entry("", 60, 0))); // no pulse, no Vorgabe
    EXPECT_TRUE(similar(entry("", 40, 0, "intervall-5x2"), entry("intervall", 40, 4, "intervall-5x2")));
    EXPECT_FALSE(similar(fresh, entry("test", 60, 2, "standardtest-12 begin=0 from=301 to=1501")));
}

TEST(MobeatzProgressTest, LeavesOutExcludedAndSimulatedTrainings) {
    TrainingInfo info;
    EXPECT_TRUE(counts(info));
    info.excluded = true;
    EXPECT_FALSE(counts(info));
    info.excluded = false;
    info.simulated = true;
    EXPECT_FALSE(counts(info));
}

TEST(MobeatzProgressTest, GroupsWhatIsComparableWithTheNewest) {
    const QVector<Entry> entries{entry("grundlage", 60, 2), entry("intervall", 30, 4), entry("grundlage", 45, 2),
                                 entry("", 60, 2), entry("grundlage", 40, 2)};
    // 40 minutes are too short for 60 but fit 45: the last one gets a group of its own with the 45 in it
    EXPECT_EQ(QVector<Group>({{0, 2}, {1}, {4, 2}}), groups(entries));
}

TEST(MobeatzProgressTest, SaysBySoMuchPercentItHasChanged) {
    // All on the line from 1.00 to 1.06 in 30 days
    EXPECT_EQ("Effizienz +6 % in 4 Wochen", said({1.00, 1.02, 1.04, 1.06}));
    EXPECT_EQ("Effizienz −6 % in 4 Wochen", said({1.00, 0.98, 0.96, 0.94}));
    // Mean 1.03, slope 0.9 / 500 = 0.0018 a day: from 1.003 to 1.057, 5.4 %. The values are 0.003 and 0.009 off the
    // line, its standard error is 0.00042 a day, the slope is 4.2 times that and 2.92 is needed
    const Trend trend = Progress::trend(points({1.00, 1.03, 1.03, 1.06}));
    EXPECT_EQ(Trend::Better, trend.state);
    EXPECT_NEAR(1.003, trend.before, 1e-9);
    EXPECT_NEAR(1.057, trend.after, 1e-9);
    EXPECT_NEAR(5.38, trend.percent(), 0.01);
}

TEST(MobeatzProgressTest, DoesNotTakeScatterForProgress) {
    // The same slope of 0.0018 a day, 5 %. But 0.018 to 0.074 off the line: only 0.55 times the standard error
    EXPECT_EQ("Effizienz etwa gleich in 4 Wochen", said({1.00, 1.10, 0.98, 1.10}));
    // On the line but less than 2 %
    EXPECT_EQ("Effizienz etwa gleich in 4 Wochen", said({1.000, 1.005, 1.010, 1.015}));
    EXPECT_EQ("Effizienz etwa gleich in 4 Wochen", said({1, 1, 1, 1}));
}

TEST(MobeatzProgressTest, SaysNothingWithTooFewTrainings) {
    EXPECT_EQ("Effizienz: noch zu wenige vergleichbare Trainings, 3 von mindestens 4", said({1.00, 1.05, 1.10}));
    const double missing = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ("Effizienz: noch zu wenige vergleichbare Trainings, 3 von mindestens 4", said({1.00, missing, 1.05, 1.10}));
}

TEST(MobeatzProgressTest, SaysNothingAboutAFewDays) {
    QVector<Point> close;
    for (int i = 0; i < 4; i++)
        close.append({firstDay.addDays(2 * i), 1 + 0.02 * i});
    EXPECT_EQ("Effizienz: die Trainings liegen noch zu dicht beieinander, 6 von mindestens 7 Tagen",
              statement("Effizienz", trend(close)).toStdString());
    close.last().date = firstDay.addDays(9);
    EXPECT_EQ("Effizienz +6 % in 9 Tagen", statement("Effizienz", trend(close)).toStdString());
}

TEST(MobeatzProgressTest, KeepsStandardtestsOfOtherConditionsApart) {
    const Entry test = entry("test", 30, 3, "standardtest-12 begin=0 from=300 to=1500");
    EXPECT_TRUE(comparable(test, entry("test", 30, 4, "standardtest-12 begin=1 from=301 to=1501")));
    EXPECT_FALSE(comparable(test, entry("test", 30, 3, "standardtest-10 begin=0 from=300 to=1500")));
    EXPECT_FALSE(comparable(test, entry("test", 30, 3, "standardtest-12 begin=0 from=300 to=1100"))) << "stopped early";
    EXPECT_FALSE(comparable(test, entry("test", 30, 3)));
    EXPECT_FALSE(comparable(entry("test", 30, 3), test));
    Entry corrected = test;
    corrected.info.powerFactor = 0.5;
    EXPECT_FALSE(comparable(test, corrected));
}

TEST(MobeatzProgressTest, CallsLessBetterWhereItIs) {
    const Trend pulse = Progress::trend(points({150, 147, 144, 141}), {true});
    EXPECT_EQ(Trend::Better, pulse.state);
    EXPECT_EQ("Puls bei 150 Watt −6 % in 4 Wochen", statement("Puls bei 150 Watt", pulse).toStdString());
    EXPECT_EQ(Trend::Worse, Progress::trend(points({141, 144, 147, 150}), {true}).state);
}

TEST(MobeatzProgressTest, SaysTheChangeOfAPercentageInPoints) {
    // Around 0 a change in percent of the value says nothing
    const Scale points{true, QStringLiteral("Prozentpunkte")};
    const auto said = [&](const QVector<double> &values) {
        return statement("Effizienzabfall", Progress::trend(::points(values), points)).toStdString();
    };
    EXPECT_EQ("Effizienzabfall −6 Prozentpunkte in 4 Wochen", said({5, 3, 1, -1}));
    EXPECT_EQ("Effizienzabfall +6 Prozentpunkte in 4 Wochen", said({-1, 1, 3, 5}));
    EXPECT_EQ("Effizienzabfall etwa gleich in 4 Wochen", said({0.1, 0.5, 0.9, 1.3})); // 1.2 points
    EXPECT_EQ("Effizienzabfall etwa gleich in 4 Wochen", said({0, 0, 0, 0}));
}
