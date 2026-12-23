#include "Tools/testsettings.h"
#include "heartzones.h"
#include "trainingfiles.h"
#include "trainingstore.h"

#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTest>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>

namespace {

class MobeatzTrainingComparisonTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTrainingComparison")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    QDateTime now = QDateTime::currentDateTime();

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.setValue(HeartZones::maximumKey, 180); // zones from 90, 108, 126, 144, 162
        settings.qsettings.sync();
        settings.activate();
        start();
    }
    void start() {
        store.reset();
        store = std::make_unique<TrainingStore>(folder.path());
    }
    TrainingComparison &comparison() { return *store->comparison(); }
    /** All the time the same power and pulse. */
    QString add(int daysAgo, double power, double heart = 120, const char *kind = "grundlage", int seconds = 1500) {
        const QString id = storeTraining(*store, now.addDays(-daysAgo).addSecs(-7200), seconds,
                                         [=](int) { return TrainingSecond{power, heart, 60, 6}; });
        store->edit(id, {{"kind", QLatin1String(kind)}});
        return id;
    }
    void compute() {
        comparison().open();
        ASSERT_TRUE(QTest::qWaitFor([&] { return !comparison().running(); }, 20000));
    }
    QVariantMap trends(int weeks = 6, const QString &first = QString()) { return comparison().trends(first, weeks); }
    static std::string text(const QVariantMap &trends, const char *name) {
        return trends[QLatin1String(name)].toMap()["text"].toString().toStdString();
    }
    static QVariantMap best(const QVariantMap &trends, const char *id) {
        for (const QVariant &one : trends["bests"].toList())
            if (one.toMap()["id"].toString() == QLatin1String(id))
                return one.toMap();
        return {};
    }
};

} // namespace

TEST_F(MobeatzTrainingComparisonTest, ComputesTheFiguresOnceAndKeepsThem) {
    const QString id = add(1, 120);
    EXPECT_TRUE(store->figures().isEmpty());
    compute();
    ASSERT_TRUE(store->figures().contains(id));
    EXPECT_DOUBLE_EQ(120, store->figures()[id].best20);
    EXPECT_EQ(1500, store->figures()[id].zoneSeconds.at(1));

    start();
    ASSERT_TRUE(QFile::remove(folder.filePath("Trainings/" + id + ".fit"))); // nobody needs it for that any more
    QSignalSpy progressed(&comparison(), &TrainingComparison::progressed);
    compute();
    EXPECT_EQ(0, progressed.size());
    EXPECT_DOUBLE_EQ(120, store->figures()[id].best20);
}

TEST_F(MobeatzTrainingComparisonTest, DoesNotWaitForTheFiles) {
    for (int day = 1; day <= 3; day++)
        add(day, 120);
    comparison().open();
    EXPECT_TRUE(comparison().running());
    EXPECT_EQ(3, comparison().total());
    EXPECT_EQ(0, comparison().done());
    ASSERT_TRUE(QTest::qWaitFor([&] { return !comparison().running(); }, 20000));
    EXPECT_EQ(3, store->figures().size());
    // A training that comes while the page is open
    add(0, 120);
    EXPECT_TRUE(QTest::qWaitFor([&] { return store->figures().size() == 4; }, 20000));
}

TEST_F(MobeatzTrainingComparisonTest, CanBeLeftWhileItComputes) {
    for (int day = 1; day <= 3; day++)
        add(day, 120);
    comparison().open();
    comparison().compare({store->all().at(0).id, store->all().at(1).id});
    start(); // destroys the store with its threads
    EXPECT_EQ(3, store->all().size());
}

TEST_F(MobeatzTrainingComparisonTest, ComputesAgainWhenALongerExportHasCome) {
    const QDateTime begin = now.addDays(-1);
    const QString id = storeTraining(*store, begin, 1500);
    compute();
    ASSERT_EQ(1500, store->figures()[id].zoneSeconds.at(1));
    storeTraining(*store, begin, 1600);
    EXPECT_FALSE(store->figures().contains(id));
    ASSERT_TRUE(QTest::qWaitFor([&] { return store->figures().contains(id); }, 20000));
    EXPECT_EQ(1600, store->figures()[id].zoneSeconds.at(1));
}

TEST_F(MobeatzTrainingComparisonTest, FindsTheTrendOfComparableTrainings) {
    // 1.00, 1.02, 1.04 and 1.06 W per bpm on the line, and what does not belong to them
    add(31, 120);
    add(21, 122.4);
    add(11, 124.8);
    add(1, 127.2);
    add(5, 200, 120, "intervall");
    add(6, 200, 120, "grundlage", 3000);
    add(60, 60);
    compute();
    const QVariantMap found = trends();
    // The file holds whole watts: 120, 122, 124, 127
    EXPECT_EQ("Effizienz +6 % in 4 Wochen", text(found, "efficiency"));
    EXPECT_EQ("Leistung bei Puls 120 +6 % in 4 Wochen", text(found, "powerAtPulse"));
    EXPECT_EQ(120, found["pulse"].toInt());
    EXPECT_EQ(4, found["efficiency"].toMap()["points"].toList().size());
    EXPECT_EQ(1, found["groups"].toList().size()); // one training alone has nothing to be compared with
}

TEST_F(MobeatzTrainingComparisonTest, FollowsThePulseAtAPowerAndTheDropOfTheEfficiency) {
    // Half of the time 140 W, half 160 W. The pulse is lower from training to training: 137, 134, 131, 128 bpm on
    // average, and rises by 8, 6, 4 and 2 bpm in the second half
    const auto add = [&](int daysAgo, double heart, double climb) {
        const QString id = storeTraining(*store, now.addDays(-daysAgo).addSecs(-7200), 2700, [=](int s) {
            return TrainingSecond{s / 150 % 2 ? 160.0 : 140.0, heart + (s >= 1500 ? climb : 0), 60, 6};
        });
        store->edit(id, {{"kind", "grundlage"}});
        return id;
    };
    add(31, 133, 8);
    add(21, 131, 6);
    const QString wrong = add(11, 129, 4);
    add(1, 127, 2);
    const QString excluded = add(8, 180, 0), simulated = add(9, 180, 0);
    store->exclude(excluded, true);
    store->set(simulated, {{"simulated", 1}});
    compute();
    EXPECT_EQ("Puls bei 150 Watt −7 % in 4 Wochen", text(trends(), "pulseAtPower"));
    EXPECT_EQ(1, trends()["pulseAtPower"].toMap()["change"].toInt());
    // 1 - 133 / 141 is 5.7 %, 1 - 127 / 129 is 1.6 %
    EXPECT_EQ("Effizienzabfall −4 Prozentpunkte in 4 Wochen", text(trends(), "efficiencyDrop"));
    EXPECT_EQ(4, trends()["efficiencyDrop"].toMap()["points"].toList().size());

    // With half the watts it does not reach 150 any more, its drop stays
    ASSERT_TRUE(store->correct(wrong, 0.5, 1));
    EXPECT_EQ("Puls bei 150 Watt: noch zu wenige vergleichbare Trainings, 3 von mindestens 4", text(trends(), "pulseAtPower"));
    EXPECT_EQ("Effizienzabfall −4 Prozentpunkte in 4 Wochen", text(trends(), "efficiencyDrop"));
}

TEST_F(MobeatzTrainingComparisonTest, ComputesWhatBuild41HasNotComputed) {
    const QString id = storeTraining(*store, now.addDays(-1), 2700, [](int s) {
        return TrainingSecond{s / 150 % 2 ? 160.0 : 140.0, 140, 60, 6};
    });
    store->edit(id, {{"kind", "grundlage"}, {"note", "gut"}});
    store->correct(id, 1.01, 1);
    store.reset();
    ASSERT_NO_FATAL_FAILURE(leaveAsBuild41(folder.path()));
    {
        // Figures of version 1 without the new ones
        QSqlDatabase old = QSqlDatabase::addDatabase("QSQLITE", "build41");
        old.setDatabaseName(folder.filePath("mobeatz.sqlite"));
        ASSERT_TRUE(old.open());
        QSqlQuery query(old);
        ASSERT_TRUE(query.exec(QString("INSERT OR REPLACE INTO figures VALUES ('%1', 1, 2700, "
                                       "'{\"best20\":150,\"pulses\":[140,2400,360000],\"zones\":[0,0,2700,0,0]}')").arg(id)));
    }
    QSqlDatabase::removeDatabase("build41");
    start();
    EXPECT_EQ("gut", store->info(id).note.toStdString());
    EXPECT_DOUBLE_EQ(1.01, store->info(id).powerFactor);
    EXPECT_FALSE(store->figures().contains(id));
    compute();
    ASSERT_TRUE(store->figures().contains(id));
    EXPECT_NEAR(140, store->figures()[id].pulseByPower.at(150), 0.01);
    EXPECT_NEAR(0, store->figures()[id].efficiencyDrop, 2);
}

TEST_F(MobeatzTrainingComparisonTest, FollowsThePulserholung) {
    const auto measured = [&](int daysAgo, int beats) {
        const QString id = add(daysAgo, 120);
        store->set(id, {{"heart_recovery", beats}});
        return id;
    };
    measured(31, 20);
    measured(21, 22);
    measured(11, 25);
    const QString simulated = measured(9, 60), excluded = measured(8, 60);
    store->set(simulated, {{"simulated", 1}});
    store->exclude(excluded, true);
    add(5, 120); // skipped
    compute();
    EXPECT_EQ("Pulserholung: noch zu wenige vergleichbare Trainings, 3 von mindestens 4", text(trends(), "heartRecovery"));
    measured(1, 26);
    compute();
    EXPECT_EQ("Pulserholung +6 Schläge in 4 Wochen", text(trends(), "heartRecovery"));
    EXPECT_EQ(4, trends()["heartRecovery"].toMap()["points"].toList().size());
}

TEST_F(MobeatzTrainingComparisonTest, HintsAtTooFewTrainings) {
    add(21, 120);
    add(11, 124);
    add(1, 128);
    add(2, 128, 120, "");
    compute();
    EXPECT_EQ("Effizienz: noch zu wenige vergleichbare Trainings, 3 von mindestens 4", text(trends(), "efficiency"));
    EXPECT_EQ(1, trends()["withoutKind"].toInt());
}

TEST_F(MobeatzTrainingComparisonTest, CountsCorrectionsButNoExcludedAndSimulatedTrainings) {
    add(31, 120);
    add(21, 122);
    const QString wrong = add(11, 248);
    add(1, 127);
    const QString excluded = add(8, 300), simulated = add(9, 300);
    store->exclude(excluded, true);
    store->set(simulated, {{"simulated", 1}});
    compute();
    EXPECT_EQ("Effizienz etwa gleich in 4 Wochen", text(trends(), "efficiency"));
    EXPECT_DOUBLE_EQ(248, best(trends(), "best20")["value"].toDouble());
    ASSERT_TRUE(store->correct(wrong, 0.5, 1));
    EXPECT_EQ("Effizienz +6 % in 4 Wochen", text(trends(), "efficiency"));
    EXPECT_EQ("Leistung bei Puls 120 +6 % in 4 Wochen", text(trends(), "powerAtPulse"));
    EXPECT_DOUBLE_EQ(127, best(trends(), "best20")["value"].toDouble());
}

TEST_F(MobeatzTrainingComparisonTest, NamesTheBestValuesWithTheirDate) {
    add(400, 150, 150, "test");
    const QString steady = add(3, 120, 120);
    add(2, 118, 120);
    const QString hard = storeTraining(*store, now.addDays(-1).addSecs(-7200), 1300, [](int s) {
        return TrainingSecond{s >= 500 && s < 800 ? 210.0 : 90.0, 130, 60, 6};
    });
    compute();
    const QVariantMap found = trends();
    EXPECT_DOUBLE_EQ(210, best(found, "best5")["value"].toDouble());
    EXPECT_EQ(hard, best(found, "best5")["training"].toString());
    EXPECT_DOUBLE_EQ(150, best(found, "best20")["value"].toDouble()); // of all times
    EXPECT_EQ(now.addDays(-400).addSecs(-7200).date(), best(found, "best20")["date"].toDateTime().date());
    // Efficiency only among comparable trainings
    EXPECT_DOUBLE_EQ(1, best(found, "efficiency")["value"].toDouble());
    EXPECT_EQ(steady, best(found, "efficiency")["training"].toString());
    EXPECT_DOUBLE_EQ(120, best(found, "powerAtPulse")["value"].toDouble());
}

TEST_F(MobeatzTrainingComparisonTest, AddsUpTheZonesOfEveryWeek) {
    const QString first = add(8, 120, 120);        // zone 2
    add(1, 120, 130, "intervall", 600);            // zone 3
    compute();
    const QVariantMap found = trends();
    const QVariantList weeks = found["weeks"].toList();
    ASSERT_GE(weeks.size(), 6);
    EXPECT_LE(weeks.size(), 7);
    EXPECT_EQ(1, weeks.last().toMap()["start"].toDate().dayOfWeek());
    QVector<int> sums(5);
    for (const QVariant &week : weeks) {
        const QDate monday = week.toMap()["start"].toDate();
        const QDate day = store->info(first).start.date();
        const QVariantList seconds = week.toMap()["seconds"].toList();
        if (day >= monday && day < monday.addDays(7))
            EXPECT_EQ(1500, seconds.at(1).toInt());
        for (int i = 0; i < 5; i++)
            sums[i] += seconds.at(i).toInt();
    }
    EXPECT_EQ(QVector<int>({0, 1500, 600, 0, 0}), sums);
}

TEST_F(MobeatzTrainingComparisonTest, OffersTrainingsAndMarksTheComparableOnes) {
    const QString newest = add(1, 120), similar = add(2, 130), other = add(3, 120, 120, "locker");
    store->exclude(add(4, 120), true);
    compute();
    const QVariantList all = comparison().candidates({newest, similar});
    ASSERT_EQ(3, all.size());
    EXPECT_FALSE(all.at(0).toMap()["comparable"].toBool()); // it is the first itself
    EXPECT_EQ(similar, all.at(1).toMap()["id"].toString());
    EXPECT_TRUE(all.at(1).toMap()["comparable"].toBool());
    EXPECT_EQ(other, all.at(2).toMap()["id"].toString());
    EXPECT_FALSE(all.at(2).toMap()["comparable"].toBool());
}

TEST_F(MobeatzTrainingComparisonTest, LaysTrainingsOverEachOther) {
    const QString longer = add(1, 120, 120, "grundlage", 1800);
    const QString shorter = add(2, 100, 125, "grundlage", 1500);
    store->correct(shorter, 2, 1);
    comparison().compare({longer, shorter});
    ASSERT_TRUE(QTest::qWaitFor([&] { return !comparison().compared().isEmpty(); }, 20000));
    const QVariantMap compared = comparison().compared();
    EXPECT_EQ(1800, compared["seconds"].toInt());
    EXPECT_EQ(6, compared["step"].toInt()); // 300 points
    EXPECT_TRUE(compared["comparable"].toBool());
    EXPECT_EQ(125, compared["pulse"].toInt()); // 122.5 to the next 5
    const QVariantMap a = compared["trainings"].toList().at(0).toMap(), b = compared["trainings"].toList().at(1).toMap();
    EXPECT_EQ(longer, a["id"].toString());
    EXPECT_EQ(300, a["power"].toList().size());
    EXPECT_EQ(250, b["power"].toList().size()); // the same time axis
    EXPECT_DOUBLE_EQ(200, b["power"].toList().at(100).toDouble());
    EXPECT_DOUBLE_EQ(1.6, b["efficiencyCourse"].toList().at(100).toDouble());
    EXPECT_TRUE(std::isnan(b["efficiencyCourse"].toList().at(49).toDouble())); // the first 5 minutes say nothing
    EXPECT_FALSE(std::isnan(b["efficiencyCourse"].toList().at(50).toDouble()));
    EXPECT_DOUBLE_EQ(125, b["heart"].toList().at(100).toDouble());
    EXPECT_DOUBLE_EQ(6, b["resistance"].toList().at(100).toDouble());
    EXPECT_DOUBLE_EQ(200, b["averagePower"].toDouble());
    EXPECT_DOUBLE_EQ(1.6, b["efficiency"].toDouble());
    EXPECT_DOUBLE_EQ(200, b["powerAtPulse"].toDouble());
    EXPECT_EQ(1500, b["zoneSeconds"].toList().at(1).toInt());

    // The bands of their curves, with the correction
    const QVariantMap curve = b["curve"].toMap();
    ASSERT_EQ(1, curve["band"].toList().size());
    EXPECT_DOUBLE_EQ(200, curve["band"].toList().at(0).toMap()["watts"].toDouble());
    EXPECT_DOUBLE_EQ(125, curve["band"].toList().at(0).toMap()["middle"].toDouble());

    // A correction while they are shown
    store->correct(shorter, 1, 1);
    ASSERT_TRUE(QTest::qWaitFor([&] {
        return comparison().compared()["trainings"].toList().value(1).toMap()["averagePower"].toDouble() == 100;
    }, 20000));
    comparison().compare({});
    EXPECT_TRUE(comparison().compared().isEmpty());
}

TEST_F(MobeatzTrainingComparisonTest, SaysThatAFileIsMissing) {
    const QString lost = add(1, 120), there = add(2, 120);
    ASSERT_TRUE(QFile::remove(folder.filePath("Trainings/" + lost + ".fit")));
    compute(); // comes to an end
    EXPECT_EQ(1, store->figures().size());
    comparison().compare({lost, there});
    ASSERT_TRUE(QTest::qWaitFor([&] { return !comparison().compared().isEmpty(); }, 20000));
    EXPECT_FALSE(comparison().compared()["trainings"].toList().at(0).toMap()["valid"].toBool());
    EXPECT_TRUE(comparison().compared()["trainings"].toList().at(1).toMap()["valid"].toBool());
}

TEST_F(MobeatzTrainingComparisonTest, ForgetsTheFiguresOfADeletedTraining) {
    const QString id = add(1, 120);
    compute();
    ASSERT_TRUE(store->remove(id, false));
    EXPECT_TRUE(store->figures().isEmpty());
    EXPECT_TRUE(trends()["groups"].toList().isEmpty());
}
