#include "Tools/testsettings.h"
#include "rawrecorder.h"
#include "resumestate.h"
#include "statictrainer.h"
#include "trainingfiles.h"
#include "trainingstore.h"

#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlRecord>
#include <gtest/gtest.h>

namespace {

const QDateTime begin(QDate(2026, 12, 21), QTime(18, 30));

/** Fortsetzen in the store: which training can be resumed, and what is stored in the end. */
class MobeatzResumeStoreTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzResumeStore")};
    QTemporaryDir folder, qz, recordings;
    ResumeState state;
    QString recording = QStringLiteral("1.mobraw");
    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        RawRecorder::setFolder(recordings.path());
        state.machine = ELLIPTICAL;
        state.trainer = QStringLiteral("Testgerät");
    }
    void TearDown() override { RawRecorder::setFolder(QString()); }

    /** One second of a running training after the other, first to last. The time of day of the second 0 is start. */
    void train(TrainingStore &store, LiveState &live, StaticTrainer &trainer, const QDateTime &start, int first, int last,
               const QString &plan = QString()) {
        for (int second = first; second <= last; second++) {
            trainer.setSeconds(second);
            live.update(&trainer);
            store.track(live, recording, trainer.evaluation.changes(), plan,
                        start.addSecs(second - first).toMSecsSinceEpoch(), state.toString());
        }
    }
    /** A whole one. Returns its id. */
    QString trained(TrainingStore &store, int seconds = 600, bool simulated = false) {
        StaticTrainer trainer(100, 120, 60, 6);
        trainer.setProperty(LiveState::simulatedProperty, simulated);
        LiveState live;
        train(store, live, trainer, begin, 0, seconds - 1);
        return store.finish(exported("a.fit", trainingLines(begin, seconds)));
    }
    QString exported(const char *name, const QList<SessionLine> &lines) {
        return writeTraining(qz.filePath(QLatin1String(name)), lines);
    }
    static qint64 after(int seconds) { return begin.addSecs(seconds).toMSecsSinceEpoch(); }
};

TEST_F(MobeatzResumeStoreTest, OffersTheLastTrainingForAnHourAfterItsLastValue) {
    TrainingStore store(folder.path());
    const QString id = trained(store, 600);
    EXPECT_EQ(id, store.resumable(ELLIPTICAL, false, after(600 + 1)).id);
    EXPECT_EQ(id, store.resumable(ELLIPTICAL, false, after(600 + 59 * 60)).id);
    EXPECT_EQ(QString(), store.resumable(ELLIPTICAL, false, after(600 + 61 * 60)).id);
}

TEST_F(MobeatzResumeStoreTest, CountsThePausesOfTheTrainingToItsEnd) {
    TrainingStore store(folder.path());
    const QString id = trained(store, 600);
    store.set(id, {{"pauses", "100 300,200 600"}});
    EXPECT_EQ(id, store.resumable(ELLIPTICAL, false, after(600 + 900 + 59 * 60)).id);
    EXPECT_EQ(QString(), store.resumable(ELLIPTICAL, false, after(600 + 900 + 61 * 60)).id);
}

TEST_F(MobeatzResumeStoreTest, OffersNothingOnAnotherMachineOrBetweenSimulationAndReality) {
    TrainingStore store(folder.path());
    const qint64 now = after(1000);
    const QString id = trained(store, 600);
    EXPECT_EQ(QString(), store.resumable(BIKE, false, now).id);
    EXPECT_EQ(QString(), store.resumable(ELLIPTICAL, true, now).id);
    EXPECT_EQ(id, store.resumable(ELLIPTICAL, false, now).id);
}

TEST_F(MobeatzResumeStoreTest, OffersOnlyTheLastTraining) {
    TrainingStore store(folder.path());
    trained(store, 600);
    // A training after it on the bike: the one before it is over
    state.machine = BIKE;
    StaticTrainer trainer(100, 120, 60, 6);
    LiveState live;
    train(store, live, trainer, begin.addSecs(900), 0, 60);
    const QString ride = store.finish(exported("b.fit", trainingLines(begin.addSecs(900), 61)));
    EXPECT_EQ(QString(), store.resumable(ELLIPTICAL, false, after(1000)).id);
    EXPECT_EQ(ride, store.resumable(BIKE, false, after(1000)).id);
}

TEST_F(MobeatzResumeStoreTest, OffersNoTrainingWithoutAKnownMachine) {
    TrainingStore store(folder.path());
    state = ResumeState(); // as before the update
    trained(store, 600);
    EXPECT_EQ(QString(), store.resumable(ELLIPTICAL, false, after(700)).id);
    EXPECT_EQ(QString(), store.resumable(UNKNOWN, false, after(700)).id);
}

TEST_F(MobeatzResumeStoreTest, AResumedTrainingStaysOneWithTheTimeBetweenAsAPause) {
    TrainingStore store(folder.path());
    const QString id = trained(store, 600);
    ASSERT_TRUE(store.edit(id, {{"name", "Feierabend"}, {"note", "gut"}, {"kind", "locker"}}));
    ASSERT_TRUE(store.set(id, {{"heart_recovery", 30}, {"plan", "vorgabe-1"}, {"pulse_control", "10 start 6 130"}}));
    QSignalSpy finished(&store, &TrainingStore::finished);

    ASSERT_TRUE(store.resume(id));
    recording = QStringLiteral("2.mobraw");
    StaticTrainer trainer(150, 130, 60, 8);
    LiveState live;
    trainer.setSeconds(599);
    live.update(&trainer);
    train(store, live, trainer, begin.addSecs(1800), 600, 899);
    EXPECT_EQ(id, store.finish(exported("b.fit", trainingLines(begin, 900))));

    ASSERT_EQ(1, store.all().size());
    ASSERT_EQ(1, finished.size()) << "it is over like any training: summary, Pulserholung, Health Connect";
    EXPECT_EQ(id, finished.at(0).at(0).toString());
    const TrainingInfo info = store.info(id);
    EXPECT_EQ(900, info.seconds);
    EXPECT_EQ(900, store.load(id).power.size());
    ASSERT_EQ(1, info.pauses.size());
    EXPECT_EQ(599, info.pauses.at(0).second);
    EXPECT_NEAR(1200, info.pauses.at(0).duration, 1);
    EXPECT_EQ("Feierabend", info.name.toStdString());
    EXPECT_EQ("gut", info.note.toStdString());
    EXPECT_EQ("locker", info.kind.toStdString());
    EXPECT_EQ("vorgabe-1", info.plan.toStdString()) << "it was over before the end";
    EXPECT_EQ(1, info.pulseControl.size());
    EXPECT_EQ(QStringList({"1.mobraw", "2.mobraw"}), info.recordings);
    EXPECT_TRUE(std::isnan(info.heartRecovery)) << "of the middle of the training";
}

// From before Fortsetzen: all of it stays, and nobody knows on which machine it was
TEST_F(MobeatzResumeStoreTest, TheTrainingsOfTheVersionBeforeStay) {
    QString id;
    {
        TrainingStore store(folder.path());
        id = trained(store, 600);
        ASSERT_TRUE(store.edit(id, {{"name", "Hügel"}, {"note", "gut"}}));
    }
    QVector<QStringList> steps = TrainingStore::schema();
    while (!steps.isEmpty() && !steps.constLast().join(' ').contains("resume"))
        steps.removeLast();
    ASSERT_FALSE(steps.isEmpty());
    steps.removeLast();
    {
        QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "before");
        database.setDatabaseName(folder.filePath("before.sqlite"));
        ASSERT_TRUE(database.open());
        ASSERT_TRUE(TrainingStore::migrate(database, steps));
        QSqlQuery query(database);
        ASSERT_TRUE(query.exec("SELECT * FROM trainings"));
        QStringList columns;
        for (int i = 0; i < query.record().count(); i++)
            columns << query.record().fieldName(i);
        EXPECT_FALSE(columns.contains("resume"));
        query.prepare("ATTACH DATABASE ? AS now");
        query.addBindValue(folder.filePath("mobeatz.sqlite"));
        ASSERT_TRUE(query.exec());
        ASSERT_TRUE(query.exec(QString("INSERT INTO trainings (%1) SELECT %1 FROM now.trainings").arg(columns.join(','))));
    }
    QSqlDatabase::removeDatabase("before");
    ASSERT_TRUE(QFile::remove(folder.filePath("mobeatz.sqlite")));
    ASSERT_TRUE(QFile::rename(folder.filePath("before.sqlite"), folder.filePath("mobeatz.sqlite")));

    TrainingStore store(folder.path());
    ASSERT_EQ(1, store.all().size());
    EXPECT_EQ("Hügel", store.info(id).name.toStdString());
    EXPECT_EQ("gut", store.info(id).note.toStdString());
    EXPECT_EQ(600, store.load(id).power.size());
    EXPECT_EQ(QString(), store.resumable(ELLIPTICAL, false, after(700)).id);
}

TEST_F(MobeatzResumeStoreTest, ResumesTwice) {
    TrainingStore store(folder.path());
    const QString id = trained(store, 600);
    const auto goOn = [&](const QDateTime &start, int first, int last) {
        ASSERT_TRUE(store.resume(id));
        StaticTrainer trainer(150, 130, 60, 8);
        LiveState live;
        trainer.setSeconds(first - 1);
        live.update(&trainer);
        train(store, live, trainer, start, first, last);
        ASSERT_EQ(id, store.finish(exported("b.fit", trainingLines(begin, last + 1))));
    };
    goOn(begin.addSecs(1800), 600, 899);
    EXPECT_EQ(id, store.resumable(ELLIPTICAL, false, after(2100 + 59 * 60)).id) << "the hour begins again";
    EXPECT_EQ(QString(), store.resumable(ELLIPTICAL, false, after(2100 + 61 * 60)).id);
    goOn(begin.addSecs(2400), 900, 999);
    ASSERT_EQ(1, store.all().size());
    const TrainingInfo info = store.info(id);
    EXPECT_EQ(1000, info.seconds);
    ASSERT_EQ(2, info.pauses.size());
    EXPECT_EQ(899, info.pauses.at(1).second);
    EXPECT_NEAR(300, info.pauses.at(1).duration, 2);
}

// Whatever goes wrong, what was stored is still there
TEST_F(MobeatzResumeStoreTest, NothingStoredIsLostOrShortened) {
    TrainingStore store(folder.path());
    const QString id = trained(store, 600);
    EXPECT_FALSE(store.resume(QStringLiteral("unbekannt")));
    QSignalSpy finished(&store, &TrainingStore::finished);

    // Ended before anything was added, an export that is broken, one that is shorter, and one of another training
    ASSERT_TRUE(store.resume(id));
    EXPECT_EQ(id, store.finish(exported("b.fit", trainingLines(begin, 600))));
    EXPECT_EQ(1, finished.size());
    ASSERT_TRUE(store.resume(id));
    const QString broken = exported("c.fit", trainingLines(begin, 700));
    QFile(broken).resize(1000);
    EXPECT_EQ(QString(), store.finish(broken));
    ASSERT_TRUE(store.resume(id));
    EXPECT_EQ(id, store.finish(exported("d.fit", trainingLines(begin, 100))));
    ASSERT_TRUE(store.resume(id));
    EXPECT_NE(id, store.finish(exported("e.fit", trainingLines(begin.addSecs(5), 900))));

    EXPECT_EQ(2, store.all().size());
    EXPECT_EQ(600, store.info(id).seconds);
    EXPECT_EQ(600, store.load(id).power.size());
    EXPECT_EQ(QStringList({"1.mobraw"}), store.info(id).recordings);
}

TEST_F(MobeatzResumeStoreTest, ATrainingCannotBeDeletedWhileItGoesOn) {
    TrainingStore store(folder.path());
    const QString id = trained(store, 600);
    ASSERT_TRUE(store.resume(id));
    EXPECT_FALSE(store.remove(id, false));
    EXPECT_EQ(600, store.load(id).power.size());
}

/** A crash: the store is gone, what it has noted and the backups of QZ stay. */
class MobeatzResumeAfterCrashTest : public MobeatzResumeStoreTest {
  protected:
    /** Trains 600 seconds, the last backup has the first ones only. */
    void crash(int backedUp = 550) {
        TrainingStore store(folder.path(), qz.path());
        StaticTrainer trainer(100, 120, 60, 6);
        LiveState live;
        trainAsNow(store, live, trainer, 0, 599);
        backup("0QZ-backup-x.fit", backedUp);
    }
    /** As train(), but at the time of the files. */
    void trainAsNow(TrainingStore &store, LiveState &live, StaticTrainer &trainer, int first, int last) {
        train(store, live, trainer, QDateTime::currentDateTime().addSecs(first - last), first, last);
    }
    void backup(const char *name, int seconds) {
        QThread::msleep(20); // the clock of the file system is some ms behind
        exported(name, trainingLines(begin, seconds));
        QThread::msleep(20);
    }
};

TEST_F(MobeatzResumeAfterCrashTest, TheTrainingIsOfferedAndGoesOnOnceItIsStored) {
    crash(550);
    TrainingStore store(folder.path(), qz.path());
    ASSERT_FALSE(store.recoverable().isEmpty());
    EXPECT_EQ(ELLIPTICAL, ResumeState::fromString(store.interrupted().resume).machine);
    EXPECT_EQ(begin.addSecs(550), store.interrupted().end());
    const QString id = store.recover();
    ASSERT_EQ(1, store.all().size());
    EXPECT_EQ(id, store.resumable(ELLIPTICAL, false, after(550 + 59 * 60)).id);
    EXPECT_EQ(QString(), store.resumable(ELLIPTICAL, false, after(550 + 61 * 60)).id);

    ASSERT_TRUE(store.resume(id));
    StaticTrainer trainer(150, 130, 60, 8);
    LiveState live;
    train(store, live, trainer, begin.addSecs(1800), 549, 700);
    EXPECT_EQ(id, store.finish(exported("b.fit", trainingLines(begin, 701))));
    ASSERT_EQ(1, store.all().size());
    EXPECT_EQ(701, store.info(id).seconds);
    ASSERT_EQ(1, store.info(id).pauses.size());
    EXPECT_EQ(549, store.info(id).pauses.at(0).second);
    EXPECT_NEAR(1250, store.info(id).pauses.at(0).duration, 1);
}

TEST_F(MobeatzResumeAfterCrashTest, WhatCameAfterTheLastBackupIsForgotten) {
    {
        TrainingStore store(folder.path(), qz.path());
        StaticTrainer trainer(100, 120, 60, 6);
        LiveState live;
        trainAsNow(store, live, trainer, 0, 599);
        trainer.setPaused(true);
        live.update(&trainer);
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        store.track(live, recording, {}, QString(), now, state.toString());
        trainer.setPaused(false);
        live.update(&trainer);
        store.track(live, recording, {}, QString(), now + 40000, state.toString());
        backup("0QZ-backup-x.fit", 550);
    }
    TrainingStore store(folder.path(), qz.path());
    EXPECT_EQ(0, store.info(store.recover()).pauses.size()) << "its second is not there any more";
}

TEST_F(MobeatzResumeAfterCrashTest, ACrashAfterResumingLosesAMinuteAtMost) {
    QString id;
    {
        TrainingStore store(folder.path(), qz.path());
        id = trained(store, 600);
        ASSERT_TRUE(store.edit(id, {{"note", "gut"}}));
        ASSERT_TRUE(store.resume(id));
        StaticTrainer trainer(150, 130, 60, 8);
        LiveState live;
        trainAsNow(store, live, trainer, 599, 900);
        backup("0QZ-backup-x.fit", 850);
    }
    TrainingStore store(folder.path(), qz.path());
    EXPECT_EQ(850, store.recoverable()["seconds"].toInt());
    EXPECT_EQ(600, store.info(id).seconds) << "until somebody has answered";
    QSignalSpy recovered(&store, &TrainingStore::recovered);
    EXPECT_EQ(id, store.recover());
    EXPECT_EQ(1, recovered.size());
    ASSERT_EQ(1, store.all().size());
    EXPECT_EQ(850, store.info(id).seconds);
    EXPECT_EQ(850, store.load(id).power.size());
    EXPECT_EQ("gut", store.info(id).note.toStdString());
    ASSERT_EQ(1, store.info(id).pauses.size());
    EXPECT_EQ(599, store.info(id).pauses.at(0).second);
    EXPECT_TRUE(store.recoverable().isEmpty());
}

TEST_F(MobeatzResumeAfterCrashTest, ACrashRightAfterResumingLeavesTheStoredTraining) {
    QString id;
    {
        TrainingStore store(folder.path(), qz.path());
        id = trained(store, 600);
        ASSERT_TRUE(store.resume(id));
        backup("0QZ-backup-x.fit", 600); // has nothing new
    }
    TrainingStore store(folder.path(), qz.path());
    EXPECT_TRUE(store.recoverable().isEmpty());
    EXPECT_EQ(600, store.load(id).power.size());
    EXPECT_EQ(id, store.resumable(ELLIPTICAL, false, after(700)).id);
}

TEST_F(MobeatzResumeAfterCrashTest, DiscardingWhatWasAddedLeavesTheStoredTraining) {
    QString id;
    {
        TrainingStore store(folder.path(), qz.path());
        id = trained(store, 600);
        ASSERT_TRUE(store.resume(id));
        StaticTrainer trainer(150, 130, 60, 8);
        LiveState live;
        trainAsNow(store, live, trainer, 599, 900);
        backup("0QZ-backup-x.fit", 850);
    }
    TrainingStore store(folder.path(), qz.path());
    store.discardRecoverable();
    EXPECT_TRUE(store.recoverable().isEmpty());
    EXPECT_EQ(600, store.load(id).power.size());
}

} // namespace
