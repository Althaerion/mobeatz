#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "mobeatzapp.h"
#include "statictrainer.h"
#include "trainingfiles.h"

#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTest>
#include <cmath>
#include <gtest/gtest.h>
#include <iostream>
#include <memory>

namespace {

/** The last trainings for the views Gebirge and Karte. */
class MobeatzEarlierTrainingsTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzEarlierTrainings")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    QDateTime now = QDateTime::currentDateTime();
    LiveState live;
    EarlierTrainings &earlier = *live.earlier();

    MobeatzEarlierTrainingsTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        store = std::make_unique<TrainingStore>(folder.path());
        earlier.setStore(store.get());
    }
    QString add(int daysAgo, double power, double heart = 100, int seconds = 300) {
        return storeTraining(*store, now.addDays(-daysAgo), seconds, [=](int) { return TrainingSecond{power, heart, 60, 6}; });
    }
    void read() {
        earlier.open();
        ASSERT_TRUE(QTest::qWaitFor([&] { return !earlier.loading(); }, 20000));
    }
    QStringList ids() const {
        QStringList ids;
        for (const QVariant &course : earlier.courses())
            ids.append(course.toMap()["id"].toString());
        return ids;
    }
    /** Notes after every change how many courses there are, and the first of all. */
    void connect(EarlierTrainings &all, QStringList &grown, QString &first) {
        QObject::connect(&all, &EarlierTrainings::changed, &spy, [&, this] {
            grown.append(QString::number(ids().size()));
            if (first.isEmpty() && !ids().isEmpty())
                first = ids().first();
        });
    }
    QObject spy;
    static double power(const QVariant &course) { return course.toMap()["power"].toList().value(5).toDouble(); }
};

TEST_F(MobeatzEarlierTrainingsTest, AreTheLast18RealOnesTheOldestFirst) {
    QStringList all;
    for (int day = 21; day >= 1; day--)
        all.append(add(day, 100 + day));
    store->exclude(all.at(20), true);
    fakeSimulatedTraining(*store, now.addSecs(-7200));
    EXPECT_TRUE(earlier.courses().isEmpty()); // nothing is read before a view needs it
    read();
    EXPECT_EQ(all.mid(2, 18), ids());
    EXPECT_NEAR(119, power(earlier.courses().first()), 0.01);
    EXPECT_EQ(300, earlier.courses().first().toMap()["seconds"].toInt());
}

TEST_F(MobeatzEarlierTrainingsTest, SayTheirAverageEfficiencyAtOnce) {
    EXPECT_TRUE(std::isnan(earlier.efficiency()));
    add(3, 100, 100);
    add(2, 160, 100);
    add(1, 160, 0); // without a pulse
    earlier.open();
    EXPECT_NEAR(1.3, earlier.efficiency(), 0.01);
    EXPECT_EQ(3, earlier.count());
}

TEST_F(MobeatzEarlierTrainingsTest, FollowTheStoreAndReadOnlyWhatIsNew) {
    const QString first = add(3, 100), second = add(2, 120);
    read();
    QFile::remove(folder.filePath("Trainings/" + first + ".fit")); // is not read again
    const QString third = add(1, 140);
    ASSERT_TRUE(QTest::qWaitFor([&] { return ids().size() == 3; }, 20000));
    EXPECT_EQ(QStringList({first, second, third}), ids());
    store->correct(first, 1.5, 1);
    EXPECT_TRUE(QTest::qWaitFor([&] { return qAbs(power(earlier.courses().first()) - 150) < 0.1; }, 5000));
    store->remove(second, false);
    EXPECT_TRUE(QTest::qWaitFor([&] { return ids() == QStringList({first, third}); }, 5000));
}

TEST_F(MobeatzEarlierTrainingsTest, LeaveOutAMissingFile) {
    const QString first = add(2, 100), second = add(1, 120);
    QFile::remove(folder.filePath("Trainings/" + first + ".fit"));
    read();
    EXPECT_EQ(QStringList({second}), ids());
}

TEST_F(MobeatzEarlierTrainingsTest, AreGoneWithoutTheHistory) {
    add(1, 100);
    read();
    ASSERT_EQ(1, ids().size());
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/history"), false);
    settings.qsettings.sync();
    earlier.update();
    EXPECT_TRUE(ids().isEmpty());
    EXPECT_EQ(0, earlier.count());
    EXPECT_TRUE(std::isnan(earlier.efficiency()));
}

// It is still on the screen as the training of today
TEST_F(MobeatzEarlierTrainingsTest, TheOneThatJustFinishedJoinsThemWithTheNextTraining) {
    const QString old = add(1, 100);
    StaticTrainer trainer(150, 120, 60, 7);
    trainer.setSeconds(300);
    live.update(&trainer);
    read();
    const QString today = add(0, 150);
    QTest::qWait(300);
    EXPECT_EQ(QStringList({old}), ids());
    trainer.setSeconds(1);
    live.update(&trainer);
    EXPECT_TRUE(QTest::qWaitFor([&] { return ids() == QStringList({old, today}); }, 20000));
}

TEST_F(MobeatzEarlierTrainingsTest, AreReadBesideTheTraining) {
    for (int day = 18; day >= 1; day--)
        add(day, 150, 120, 3600);
    QElapsedTimer clock;
    clock.start();
    earlier.open();
    const qint64 opened = clock.elapsed();
    QStringList grown;
    QString first;
    connect(earlier, grown, first);
    ASSERT_TRUE(QTest::qWaitFor([&] { return !earlier.loading(); }, 60000));
    // The newest came first, so that the ridges in front are soon there
    ASSERT_GE(grown.size(), 18);
    EXPECT_EQ(ids().last(), first);
    std::cout << "18 trainings of an hour: open " << opened << " ms, read after " << clock.elapsed() << " ms" << std::endl;
    EXPECT_LT(opened, 200);
    EXPECT_LE(earlier.courses().first().toMap()["power"].toList().size(), 200);
}

TEST_F(MobeatzEarlierTrainingsTest, TheAppGivesThemItsStore) {
    add(1, 100);
    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    MobeatzApp app(&manager);
    app.setTrainings(store.get());
    app.live()->earlier()->open();
    EXPECT_TRUE(QTest::qWaitFor([&] { return app.live()->earlier()->courses().size() == 1; }, 20000));
}

} // namespace
