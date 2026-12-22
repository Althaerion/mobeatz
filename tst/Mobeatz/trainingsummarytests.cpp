#include "Tools/testsettings.h"
#include "heartzones.h"
#include "trainingfiles.h"
#include "trainingstore.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTest>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>

namespace {

class MobeatzTrainingSummaryTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTrainingSummary")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    const QDateTime evening{QDate(2026, 12, 20), QTime(18, 0)};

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
    /** All the time the same power and pulse. */
    QString add(int daysAgo, double power, double heart = 120, int seconds = 1500) {
        return storeTraining(*store, evening.addDays(-daysAgo), seconds,
                             [=](int) { return TrainingSecond{power, heart, 60, 6}; });
    }
    TrainingSummary &summary() { return *store->summary(); }
    QVariantMap result() { return summary().result(); }
    /** Complete, with all it had to compute. */
    QVariantMap summarized(const QString &id) {
        summary().show(id);
        EXPECT_TRUE(QTest::qWaitFor([&] { return result()["read"].toBool() && !store->comparison()->running(); }, 20000));
        return result();
    }
    std::string text(const char *name) { return result()[QLatin1String(name)].toString().toStdString(); }
    /** "best20 140 130", the new value and the one before. */
    std::string bests() {
        QStringList all;
        for (const QVariant &one : result()["bests"].toList()) {
            const QVariantMap best = one.toMap();
            all << QStringLiteral("%1 %2 %3").arg(best["id"].toString()).arg(best["value"].toDouble()).arg(best["before"].toDouble());
        }
        return all.join(", ").toStdString();
    }
};

} // namespace

TEST_F(MobeatzTrainingSummaryTest, IsThereAtOnceAndFillsUp) {
    add(5, 120);
    const QString id = add(0, 130);
    summary().show(id);
    EXPECT_EQ(id, result()["id"].toString());
    EXPECT_EQ(1500, result()["seconds"].toInt());
    EXPECT_DOUBLE_EQ(130, result()["averagePower"].toDouble());
    EXPECT_FALSE(result()["read"].toBool());
    EXPECT_NE(std::string::npos, text("bestsNote").find("noch ausgewertet"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return result()["read"].toBool() && !store->comparison()->running(); }, 20000));
    EXPECT_TRUE(result()["valid"].toBool());
    EXPECT_EQ(1500, result()["zoneSeconds"].toList().at(1).toInt());
    EXPECT_EQ(108, result()["zoneLimits"].toList().at(1).toInt());
    EXPECT_FALSE(result()["bests"].toList().isEmpty());

    summary().show(QString());
    EXPECT_TRUE(result().isEmpty());
}

TEST_F(MobeatzTrainingSummaryTest, NamesBestValuesThatAreNew) {
    add(30, 130);
    add(20, 125, 120, 1600);
    store->exclude(add(10, 300), true);
    store->set(add(9, 300), {{"simulated", 1}});
    store->edit(add(8, 300), {{"device", "laufband"}});
    const QString id = add(5, 140, 120, 1700);
    add(1, 200); // came later, says nothing about this one
    summarized(id);
    EXPECT_EQ("best5 140 130, best20 140 130, longest 1700 1600, efficiency 1.16667 1.08333", bests());
    EXPECT_EQ("", text("bestsNote"));
    EXPECT_EQ(evening.addDays(-30).date(), result()["bests"].toList().at(0).toMap()["date"].toDateTime().date());
}

TEST_F(MobeatzTrainingSummaryTest, SaysThatNoBestValueIsNew) {
    add(30, 130.4);
    summarized(add(0, 130)); // the same in whole watts
    EXPECT_EQ("", bests());
    EXPECT_EQ("Diesmal kein neuer Bestwert.", text("bestsNote"));
}

TEST_F(MobeatzTrainingSummaryTest, ComparesWithTheLastSimilarTraining) {
    add(30, 100);
    const QString similar = add(20, 120);
    store->edit(similar, {{"kind", "grundlage"}, {"name", "Abendrunde"}}); // the new one has none yet
    add(10, 120, 150);         // another zone
    add(5, 120, 120, 600);     // much shorter
    store->exclude(add(2, 110), true);
    summarized(add(0, 130));
    const QVariantMap found = result()["similar"].toMap();
    EXPECT_EQ(similar, found["id"].toString());
    EXPECT_EQ("Abendrunde", found["title"].toString().toStdString());
    EXPECT_DOUBLE_EQ(120, found["averagePower"].toDouble());
    EXPECT_DOUBLE_EQ(1, found["efficiency"].toDouble());
    EXPECT_EQ("Effizienz +8 % gegenüber dem ähnlichen Training vom 30. November 2026.", text("comparison"));

    store->correct(similar, 130.0 / 120, 1); // the same power
    summary().show(QString());
    summarized(store->all().at(0).id);
    EXPECT_EQ("Effizienz etwa gleich wie beim ähnlichen Training vom 30. November 2026.", text("comparison"));
}

TEST_F(MobeatzTrainingSummaryTest, SaysWhenNothingIsSimilar) {
    summarized(add(30, 120));
    EXPECT_TRUE(result()["similar"].toMap().isEmpty());
    EXPECT_EQ("Dein erstes Training auf diesem Gerät. Ab dem nächsten stehen hier neue Bestwerte.", text("bestsNote"));
    EXPECT_EQ("Noch gibt es kein früheres Training zum Vergleichen.", text("comparison"));
    summary().show(QString());
    summarized(add(10, 120, 160));
    EXPECT_TRUE(result()["similar"].toMap().isEmpty());
    EXPECT_EQ("Bisher war kein Training ähnlich.", text("comparison"));
}

TEST_F(MobeatzTrainingSummaryTest, ComparesWithoutAPulseOnlyTheSameVorgabe) {
    const QString before = add(20, 120, 0);
    const QString id = add(0, 130, 0);
    summarized(id);
    EXPECT_TRUE(result()["similar"].toMap().isEmpty());
    EXPECT_TRUE(std::isnan(result()["averageHeart"].toDouble()));
    EXPECT_EQ("best5 130 120, best20 130 120", bests());
    store->set(before, {{"plan", "intervall-5x2"}});
    store->set(id, {{"plan", "intervall-5x2"}}); // while the page is open, MobeatzApp notes it a moment later
    EXPECT_EQ(before, result()["similar"].toMap()["id"].toString());
    EXPECT_EQ("", text("comparison")); // no efficiency without a pulse, the values stand for themselves
}

TEST_F(MobeatzTrainingSummaryTest, JudgesNoVeryShortTraining) {
    add(20, 100, 120, 200);
    summarized(add(0, 200, 120, 200));
    EXPECT_EQ(200, result()["zoneSeconds"].toList().at(1).toInt());
    EXPECT_EQ("", bests());
    EXPECT_TRUE(result()["similar"].toMap().isEmpty());
    EXPECT_EQ("Unter 5 Minuten vergleicht die App nichts. Der Puls steigt am Anfang erst an.", text("bestsNote"));
    EXPECT_EQ("", text("comparison"));
}

TEST_F(MobeatzTrainingSummaryTest, JudgesNoSimulatedTraining) {
    add(20, 100);
    const QString id = add(0, 200);
    store->set(id, {{"simulated", 1}});
    summarized(id);
    EXPECT_EQ(1500, result()["zoneSeconds"].toList().at(1).toInt());
    EXPECT_EQ("", bests());
    EXPECT_TRUE(result()["similar"].toMap().isEmpty());
    EXPECT_EQ("Simuliertes Training. Es zählt nicht für Bestwerte und Vergleiche.", text("bestsNote"));
    EXPECT_FALSE(store->comparison()->running());
}

TEST_F(MobeatzTrainingSummaryTest, LeavesTheComparisonOfAStandardtestToItsResult) {
    const QString plan = QStringLiteral("standardtest-12 begin=0 from=301 to=1501");
    store->set(add(20, 120, 120, 1800), {{"plan", plan}, {"kind", "test"}});
    const QString id = add(0, 130, 120, 1800);
    store->set(id, {{"plan", plan}, {"kind", "test"}});
    summarized(id);
    EXPECT_TRUE(result()["test"].toBool());
    EXPECT_TRUE(result()["similar"].toMap().isEmpty());
    EXPECT_EQ("Standardtest: Das Ergebnis und den Vergleich mit deinen anderen Tests siehst du gleich nach den Angaben.",
              text("comparison"));
    EXPECT_EQ("best5 130 120, best20 130 120", bests());
    // Also one that was stopped early
    const QString brief = add(-1, 130, 120, 100);
    store->set(brief, {{"plan", plan}, {"kind", "test"}});
    summary().show(brief);
    EXPECT_EQ(0u, text("comparison").find("Standardtest"));
}

TEST_F(MobeatzTrainingSummaryTest, NamesDropAndPulseOnlyIfThisTrainingHasThem) {
    summarized(add(0, 120));
    EXPECT_TRUE(std::isnan(result()["pulseAtPower"].toDouble())); // never near 150 W
    EXPECT_NEAR(0, result()["efficiencyDrop"].toDouble(), 0.1);
    summary().show(QString());
    const QString id = storeTraining(*store, evening.addDays(1), 2700, [](int s) {
        return TrainingSecond{s / 150 % 2 ? 160.0 : 140.0, 140, 60, 6};
    });
    summarized(id);
    EXPECT_NEAR(140, result()["pulseAtPower"].toDouble(), 0.01);
    summary().show(QString());
    summarized(add(-2, 150, 140, 900));
    EXPECT_TRUE(std::isnan(result()["efficiencyDrop"].toDouble())); // too short
}

TEST_F(MobeatzTrainingSummaryTest, SaysThatTheFileCannotBeRead) {
    add(5, 120);
    const QString id = add(0, 130);
    ASSERT_TRUE(QFile::remove(folder.filePath("Trainings/" + id + ".fit")));
    summarized(id);
    EXPECT_FALSE(result()["valid"].toBool());
    EXPECT_EQ("Die Trainingsdatei ist nicht lesbar. Deshalb fehlen Zonen, Bestwerte und Vergleich.", text("bestsNote"));
}

TEST_F(MobeatzTrainingSummaryTest, FollowsALongerExportAndANewTraining) {
    const QString id = add(1, 130);
    summarized(id);
    add(1, 130, 120, 1600); // the same training, exported again
    ASSERT_TRUE(QTest::qWaitFor([&] { return result()["zoneSeconds"].toList().value(1).toInt() == 1600; }, 20000));
    EXPECT_EQ(1600, result()["seconds"].toInt());
    // The next one is finished before the file of this one has been read
    const QString next = add(0, 140), last = add(-1, 150);
    summary().show(next);
    summary().show(last);
    ASSERT_TRUE(QTest::qWaitFor([&] { return result()["read"].toBool(); }, 20000));
    EXPECT_EQ(last, result()["id"].toString());
    EXPECT_DOUBLE_EQ(150, result()["averagePower"].toDouble());
}

TEST_F(MobeatzTrainingSummaryTest, LosesNothingWhenTheAppIsClosedMeanwhile) {
    for (int day = 1; day <= 3; day++)
        add(day, 120);
    const QString id = add(0, 130);
    summary().show(id);
    start(); // destroys the store with its threads
    EXPECT_EQ(4, store->all().size());
    EXPECT_EQ(id, store->all().at(0).id);
    EXPECT_TRUE(store->recoverable().isEmpty());
    EXPECT_EQ("best5 130 120, best20 130 120, efficiency 1.08333 1", (summarized(id), bests()));
}

TEST_F(MobeatzTrainingSummaryTest, KeepsTheComparisonPageAtWork) {
    add(5, 120);
    const QString id = add(0, 130);
    store->comparison()->open();
    summarized(id);
    summary().show(QString()); // the page is still open and goes on
    add(-1, 140);
    EXPECT_TRUE(QTest::qWaitFor([&] { return store->figures().size() == 3; }, 20000));
}

TEST_F(MobeatzTrainingSummaryTest, SummarizesWithTheTrainingsOfBuild41) {
    const QString before = add(20, 120);
    store->edit(before, {{"kind", "grundlage"}, {"note", "gut"}});
    store.reset();
    {
        // Its figures are of version 1
        QSqlDatabase old = QSqlDatabase::addDatabase("QSQLITE", "build41");
        old.setDatabaseName(folder.filePath("mobeatz.sqlite"));
        ASSERT_TRUE(old.open());
        QSqlQuery query(old);
        ASSERT_TRUE(query.exec(QString("INSERT OR REPLACE INTO figures VALUES ('%1', 1, 1500, "
                                       "'{\"best20\":150,\"pulses\":[120,1200,144000],\"zones\":[0,1500,0,0,0]}')").arg(before)));
    }
    QSqlDatabase::removeDatabase("build41");
    settings.qsettings.setValue("mobeatz/last_view", "orbit");
    start();
    summarized(add(0, 130));
    EXPECT_EQ(before, result()["similar"].toMap()["id"].toString());
    EXPECT_EQ("best5 130 120, best20 130 120, efficiency 1.08333 1", bests());
    EXPECT_EQ("gut", store->info(before).note.toStdString());
    EXPECT_EQ("orbit", settings.qsettings.value("mobeatz/last_view").toString().toStdString());
}
