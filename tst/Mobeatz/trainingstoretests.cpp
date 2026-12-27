#include "Tools/testsettings.h"
#include "bodydata.h"
#include "fitdatabaseprocessor.h"
#include "livestate.h"
#include "rawrecorder.h"
#include "resumestate.h"
#include "statictrainer.h"
#include "trainingfiles.h"
#include "trainingstore.h"

#include <QSignalSpy>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>
#include <cmath>
#include <gtest/gtest.h>

namespace {

const QDateTime evening(QDate(2026, 12, 21), QTime(18, 30));

class MobeatzTrainingStoreTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTrainingStore")};
    QTemporaryDir folder, qz, recordings;
    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        QDir(qz.path()).mkdir("fit");
        RawRecorder::setFolder(recordings.path());
    }
    void TearDown() override { RawRecorder::setFolder(QString()); }

    QString exported(const char *name, const QList<SessionLine> &lines) {
        // The file system stamps with a clock some ms behind the one of the app. In a training a backup is a minute away.
        QThread::msleep(20);
        const QString file = writeTraining(qz.filePath(QLatin1String(name)), lines);
        QThread::msleep(20);
        return file;
    }
    int filesOfTrainings() { return QDir(folder.filePath("Trainings")).entryList(QDir::Files).size(); }
    static QStringList ids(const QVariantList &entries) {
        QStringList ids;
        for (const QVariant &entry : entries)
            ids.append(entry.toMap()["id"].toString());
        return ids;
    }
    /** Trains a while with the live state the app has. */
    static void trainWith(TrainingStore &store, LiveState &live, bool simulated = false, const QString &recording = QString()) {
        StaticTrainer trainer(100, 120, 60, 6);
        trainer.setProperty(LiveState::simulatedProperty, simulated);
        for (int i = 1; i <= 3; i++) {
            trainer.setSeconds(i);
            live.update(&trainer);
            store.track(live, recording);
        }
    }
};

TEST_F(MobeatzTrainingStoreTest, KeepsAFinishedTrainingWithoutAnyEntry) {
    {
        TrainingStore store(folder.path());
        QSignalSpy finished(&store, &TrainingStore::finished);
        const QString file = exported("fit/a.fit", trainingLines(evening, 600));
        const QString id = store.finish(file);
        ASSERT_EQ(1, finished.size());
        EXPECT_EQ(id, finished.at(0).at(0).toString());
        QFile::remove(file); // the copy of Mobeatz is enough
    }
    TrainingStore store(folder.path());
    ASSERT_EQ(1, store.all().size());
    const TrainingInfo info = store.all().at(0);
    EXPECT_EQ("Training vom 21. Dezember 2026, 18:30", info.title().toStdString());
    EXPECT_EQ(600, info.seconds);
    EXPECT_EQ(100, info.averagePower);
    EXPECT_EQ(QString(), info.kind);
    EXPECT_FALSE(info.simulated);
    EXPECT_EQ(600, store.load(info.id).power.size());
}

TEST_F(MobeatzTrainingStoreTest, MakesOneTrainingOfSeveralExports) {
    TrainingStore store(folder.path());
    QSignalSpy finished(&store, &TrainingStore::finished);
    const QList<SessionLine> lines = trainingLines(evening, 600);
    const QString id = store.finish(exported("fit/a.fit", lines.mid(0, 300)));
    ASSERT_TRUE(store.edit(id, {{"note", "gut"}}));
    EXPECT_EQ(id, store.finish(exported("fit/b.fit", lines)));
    EXPECT_EQ(id, store.finish(exported("fit/c.fit", lines.mid(0, 100))));

    ASSERT_EQ(1, store.all().size());
    EXPECT_EQ(1, finished.size());
    EXPECT_EQ(1, filesOfTrainings());
    EXPECT_EQ(600, store.info(id).seconds); // the longest one counts
    EXPECT_EQ(600, store.load(id).power.size());
    EXPECT_EQ("gut", store.info(id).note.toStdString());
}

TEST_F(MobeatzTrainingStoreTest, ALongGapIsAPauseFromItsBeginning) {
    TrainingStore store(folder.path());
    LiveState live;
    StaticTrainer trainer(100, 120, 60, 6);
    qint64 now = evening.toMSecsSinceEpoch();
    const auto at = [&](int second) {
        trainer.setSeconds(second);
        live.update(&trainer);
        store.track(live, QString(), {}, QString(), now += 1000);
    };
    for (int second = 1; second <= 100; second++)
        at(second);
    trainer.online = false;
    for (int second = 101; second <= 400; second++)
        at(second);
    live.goBackTo(100);
    store.goBackTo(100, now);
    trainer.setPaused(true);
    for (int i = 0; i < 60; i++)
        at(100);
    trainer.online = true;
    trainer.setPaused(false);
    for (int second = 101; second <= 200; second++)
        at(second);
    const QString id = store.finish(exported("fit/a.fit", trainingLines(evening, 201)));
    const QVector<TrainingInfo::Pause> pauses = store.info(id).pauses;
    ASSERT_EQ(1, pauses.size());
    EXPECT_EQ(100, pauses.at(0).second);
    EXPECT_NEAR(361, pauses.at(0).duration, 1);
}

TEST_F(MobeatzTrainingStoreTest, KeepsNothingWhenNobodyPedaled) {
    TrainingStore store(folder.path());
    EXPECT_EQ(QString(), store.finish(exported("fit/a.fit", trainingLines(evening, 60, [](int) {
                             return TrainingSecond{0, 80, 0, 6};
                         }))));
    EXPECT_EQ(QString(), store.finish(qz.filePath("fit/missing.fit")));
    EXPECT_EQ(0, store.all().size());
}

TEST_F(MobeatzTrainingStoreTest, TakesEntriesLaterAndKeepsThem) {
    QString id;
    {
        TrainingStore store(folder.path());
        id = storeTraining(store, evening);
        ASSERT_TRUE(store.edit(id, {{"name", " Hügel "}, {"kind", "intervall"}, {"tags", "Morgen, müde,, morgen "},
                                    {"note", "Regen;\nKomma, \"Zitat\""}, {"effort", 7}}));
        ASSERT_TRUE(store.edit(id, {{"effort", 8}}));
        EXPECT_FALSE(store.edit(id, {{"kind", "quatsch"}}));
        EXPECT_FALSE(store.edit(id, {{"effort", 11}}));
        EXPECT_FALSE(store.edit("unbekannt", {{"effort", 1}}));
    }
    TrainingStore store(folder.path());
    TrainingInfo info = store.info(id);
    EXPECT_EQ("Hügel", info.title().toStdString());
    EXPECT_EQ("intervall", info.kind.toStdString());
    EXPECT_EQ(QStringList({"Morgen", "müde"}), info.tags);
    EXPECT_EQ("Regen;\nKomma, \"Zitat\"", info.note.toStdString());
    EXPECT_EQ(8, info.effort);

    ASSERT_TRUE(store.edit(id, {{"name", ""}, {"kind", ""}, {"tags", ""}, {"note", ""}, {"effort", 0}}));
    info = store.info(id);
    EXPECT_EQ("Training vom 21. Dezember 2026, 18:30", info.title().toStdString());
    EXPECT_EQ(QStringList(), info.tags);
}

TEST_F(MobeatzTrainingStoreTest, FindsByPeriodKindAndTag) {
    TrainingStore store(folder.path());
    const QString old = storeTraining(store, evening.addMonths(-3));
    const QString easy = storeTraining(store, evening.addDays(-1));
    const QString hard = storeTraining(store, evening);
    store.edit(old, {{"kind", "intervall"}, {"tags", "Keller"}});
    store.edit(easy, {{"kind", "locker"}, {"tags", "Keller, Musik"}});
    store.edit(hard, {{"kind", "intervall"}});

    EXPECT_EQ(QStringList({hard, easy, old}), ids(store.find({})));
    EXPECT_EQ(QStringList({hard, easy}), ids(store.find({{"from", QDate(2026, 12, 20)}})));
    EXPECT_EQ(QStringList({easy, old}), ids(store.find({{"to", QDate(2026, 12, 20)}})));
    EXPECT_EQ(QStringList({hard, old}), ids(store.find({{"kind", "intervall"}})));
    EXPECT_EQ(QStringList({easy, old}), ids(store.find({{"tag", "keller"}})));
    EXPECT_EQ(QStringList({old}), ids(store.find({{"kind", "intervall"}, {"tag", "Keller"}, {"to", QDate(2026, 10, 1)}})));
    EXPECT_EQ(QStringList({"Keller", "Musik"}), store.tags());
}

TEST_F(MobeatzTrainingStoreTest, MarksSimulatedTrainingsAndHidesThem) {
    TrainingStore store(folder.path());
    LiveState live;
    trainWith(store, live, true);
    const QString simulated = storeTraining(store, evening);
    live.clear();
    trainWith(store, live, false);
    const QString real = storeTraining(store, evening.addDays(1));

    EXPECT_TRUE(store.info(simulated).simulated);
    EXPECT_FALSE(store.info(real).simulated);
    EXPECT_EQ(QStringList({real}), ids(store.find({})));
    EXPECT_EQ(QStringList({real, simulated}), ids(store.find({{"simulated", true}})));
}

TEST_F(MobeatzTrainingStoreTest, KeepsTheZonesTheTrainingHad) {
    settings.qsettings.setValue(HeartZones::maximumKey, 200); // zones from 100, 120, 140, 160, 180
    settings.qsettings.sync();
    TrainingStore store(folder.path());
    LiveState live;
    trainWith(store, live);
    const QString id = storeTraining(store, evening); // pulse 120
    EXPECT_EQ(600, store.load(id).zoneSeconds(2));

    settings.qsettings.setValue(HeartZones::maximumKey, 150);
    settings.qsettings.sync();
    EXPECT_EQ(QVector<int>({100, 120, 140, 160, 180}), store.info(id).zoneLimits);
    EXPECT_EQ(600, store.load(id).zoneSeconds(2));
    EXPECT_EQ(600, store.details(id)["zoneSeconds"].toList().at(1).toInt());
}

TEST_F(MobeatzTrainingStoreTest, AppliesCorrectionsWhenReadingAndLeavesTheFile) {
    TrainingStore store(folder.path());
    const QString id = storeTraining(store, evening);
    const QString path = QDir(folder.filePath("Trainings")).entryInfoList(QDir::Files).at(0).filePath();
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    const QByteArray before = file.readAll();

    ASSERT_TRUE(store.set(id, {{"power_factor", 0.5}, {"cadence_factor", 0.75}}));
    const Training training = store.load(id);
    EXPECT_EQ(50, training.power.at(10));
    EXPECT_EQ(45, training.cadence.at(10));
    EXPECT_EQ(120, training.heart.at(10));
    EXPECT_EQ(50, training.info.averagePower);
    EXPECT_EQ(50, store.info(id).averagePower);
    EXPECT_DOUBLE_EQ(50.0 / 120, store.info(id).efficiency());
    file.seek(0);
    EXPECT_TRUE(before == file.readAll());

    ASSERT_TRUE(store.set(id, {{"power_factor", 1}}));
    EXPECT_EQ(100, store.load(id).power.at(10));
}

TEST_F(MobeatzTrainingStoreTest, RemembersTheRecordingsOfItsOwnTraining) {
    TrainingStore store(folder.path());
    LiveState live;
    trainWith(store, live, false, recordings.filePath("1.mobraw"));
    live.clear(); // another device after a lost connection
    trainWith(store, live, false, recordings.filePath("2.mobraw"));
    const QString first = storeTraining(store, evening);
    trainWith(store, live, false, recordings.filePath("2.mobraw")); // the recorder has no new file yet
    trainWith(store, live, false, recordings.filePath("3.mobraw"));
    const QString second = storeTraining(store, evening.addDays(1));
    EXPECT_EQ(QStringList({"1.mobraw", "2.mobraw"}), store.info(first).recordings);
    EXPECT_EQ(QStringList({"3.mobraw"}), store.info(second).recordings);
}

TEST_F(MobeatzTrainingStoreTest, RemembersTheEvaluationModesOfItsOwnTraining) {
    QString first, second;
    {
        TrainingStore store(folder.path());
        LiveState live;
        const auto second_ = [&](int seconds, const QVector<Evaluation::Change> &modes) {
            StaticTrainer trainer(100, 120, 60, 6);
            trainer.setSeconds(seconds);
            live.update(&trainer);
            store.track(live, QString(), modes);
        };
        second_(1, {{0, Evaluation::Automatic}});
        second_(300, {{0, Evaluation::Automatic}, {290, Evaluation::PowerHalved}});
        // reconnected, the clock of the new device begins again
        second_(0, {{0, Evaluation::PowerHalved}});
        second_(200, {{0, Evaluation::PowerHalved}, {50, Evaluation::BothHalved}});
        first = storeTraining(store, evening);
        // still the old training: no new one begins before the clock starts again
        second_(201, {{0, Evaluation::PowerHalved}, {50, Evaluation::BothHalved}, {201, Evaluation::RawValues}});
        second_(0, {{0, Evaluation::RawValues}});
        second_(5, {{0, Evaluation::RawValues}});
        second = storeTraining(store, evening.addDays(1));
    }
    TrainingStore store(folder.path());
    const QVector<Evaluation::Change> modes = store.info(first).modes;
    ASSERT_EQ(3, modes.size());
    EXPECT_EQ(Evaluation::Automatic, modes.at(0).mode);
    EXPECT_EQ(290, modes.at(1).second);
    EXPECT_EQ(Evaluation::PowerHalved, modes.at(1).mode);
    EXPECT_EQ(350, modes.at(2).second);
    EXPECT_EQ(Evaluation::BothHalved, modes.at(2).mode);
    ASSERT_EQ(1, store.info(second).modes.size());
    EXPECT_EQ(Evaluation::RawValues, store.info(second).modes.at(0).mode);
    EXPECT_EQ(0, store.info(second).modes.at(0).second);
}

TEST_F(MobeatzTrainingStoreTest, KeepsWhatTheControlByThePulseDid) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
    settings.qsettings.sync();
    QString first, second;
    {
        TrainingStore store(folder.path());
        LiveState live;
        PulseControl &control = *live.pulseControl();
        ResistanceControl resistance;
        live.powerControl()->connectTo(&resistance);
        control.connectTo(&resistance, live.powerControl());
        QScopedPointer<StaticTrainer> trainer(new StaticTrainer(100, 120, 60, 6));
        qint64 now = 0;
        const auto at = [&](int seconds, bool online = true) {
            trainer->setSeconds(seconds);
            trainer->setHeart(120);
            trainer->online = online;
            resistance.update(trainer.data(), now += 200);
            live.update(trainer.data());
            trainer->setWatts(100);
            live.powerControl()->update(live, trainer.data(), now);
            control.update(live, trainer.data(), now);
            store.track(live, QString());
        };
        at(1);
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
        at(100);
        at(100, false); // the connection breaks
        trainer.reset(new StaticTrainer(100, 120, 60, 6));
        at(0);
        at(50);
        ASSERT_TRUE(control.start());
        at(51);
        first = storeTraining(store, evening);
        at(52);
        at(0);
        at(5);
        second = storeTraining(store, evening.addDays(1));
        EXPECT_EQ(3, store.details(first)["pulseControl"].toList().size());
        EXPECT_EQ(100, store.details(first)["pulseControl"].toList().at(1).toMap()["second"].toInt());
        EXPECT_FALSE(store.details(first)["pulseControl"].toList().at(1).toMap()["text"].toString().isEmpty());
    }
    TrainingStore store(folder.path());
    const QVector<PulseEvent> events = store.info(first).pulseControl;
    ASSERT_EQ(3, events.size());
    EXPECT_EQ(PulseEvent::Started, events.at(0).kind);
    EXPECT_EQ(1, events.at(0).second);
    EXPECT_EQ(6, events.at(0).level);
    EXPECT_EQ(PulseEvent::Disconnected, events.at(1).kind);
    EXPECT_EQ(PulseEvent::Started, events.at(2).kind);
    EXPECT_EQ(150, events.at(2).second); // 100 before the break
    EXPECT_TRUE(store.info(second).pulseControl.isEmpty());
}

// The seconds of the training stand still in a pause. The time of day does not
TEST_F(MobeatzTrainingStoreTest, NotesThePauses) {
    TrainingStore store(folder.path());
    StaticTrainer trainer(100, 120, 60, 6);
    LiveState live;
    qint64 now = 1800000000000;
    const auto train = [&](int from, int to) {
        trainer.setPaused(false);
        for (int i = from; i <= to; i++, now += 1000) {
            trainer.setSeconds(i);
            live.update(&trainer);
            store.track(live, QString(), {}, QString(), now);
        }
    };
    const auto pause = [&](int seconds) {
        trainer.setPaused(true);
        for (int i = 0; i < seconds; i++, now += 1000) {
            live.update(&trainer);
            store.track(live, QString(), {}, QString(), now);
        }
    };
    pause(30); // before the training
    train(0, 10);
    pause(45);
    train(11, 20);
    // a lost connection is no pause, the clock of the driver goes on
    trainer.online = false;
    train(21, 40);
    trainer.online = true;
    train(41, 50);
    pause(300);
    train(51, 60);
    pause(20); // stopped in the pause: the training ends before it
    const QString id = store.finish(exported("fit/a.fit", trainingLines(evening, 61)));
    pause(20);

    const QVector<TrainingInfo::Pause> pauses = store.info(id).pauses;
    ASSERT_EQ(2, pauses.size());
    EXPECT_EQ(10, pauses.at(0).second);
    EXPECT_EQ(45, pauses.at(0).duration);
    EXPECT_EQ(50, pauses.at(1).second);
    EXPECT_EQ(300, pauses.at(1).duration);
    EXPECT_TRUE(store.info(storeTraining(store, evening.addDays(1))).pauses.isEmpty());
}

TEST_F(MobeatzTrainingStoreTest, KeepsTheFtpEachTrainingWasDoneWith) {
    TrainingStore store(folder.path());
    LiveState live;
    trainWith(store, live);
    const QString without = storeTraining(store, evening);
    ASSERT_EQ(QString(), BodyData().saveFtp("210"));
    live.clear();
    trainWith(store, live);
    const QString first = storeTraining(store, evening.addDays(1));
    ASSERT_EQ(QString(), BodyData().saveFtp("230"));
    live.clear();
    trainWith(store, live);
    const QString second = storeTraining(store, evening.addDays(2));
    EXPECT_EQ(0, store.info(without).ftp); // not the 200 W of QZ
    EXPECT_EQ(210, store.info(first).ftp);
    EXPECT_EQ(230, store.info(second).ftp);
}

// Only the driver of a bike says it for sure: a crosstrainer can run as treadmill
TEST_F(MobeatzTrainingStoreTest, ATrainingOnABikeIsStoredAsCycling) {
    const auto train = [](TrainingStore &store, BLUETOOTH_TYPE machine) {
        ResumeState state;
        state.machine = machine;
        StaticTrainer trainer(100, 120, 60, 6);
        LiveState live;
        for (int i = 0; i <= 3; i++) {
            trainer.setSeconds(i);
            live.update(&trainer);
            store.track(live, QString(), {}, QString(), QDateTime::currentMSecsSinceEpoch(), state.toString());
        }
    };
    {
        TrainingStore store(folder.path(), qz.path());
        train(store, BIKE);
        const QString ride = store.finish(exported("fit/a.fit", trainingLines(evening, 600)));
        EXPECT_EQ("cycling", store.info(ride).device.toStdString());
        for (const BLUETOOTH_TYPE machine : {ELLIPTICAL, TREADMILL}) {
            train(store, machine);
            const QString other = store.finish(exported("fit/b.fit", trainingLines(evening.addDays(int(machine)), 600)));
            EXPECT_EQ("crosstrainer", store.info(other).device.toStdString());
            EXPECT_TRUE(store.edit(other, {{"device", "cycling"}}));
        }
        train(store, BIKE);
        exported("0QZ-backup-x.fit", trainingLines(evening.addDays(9), 600));
    }
    TrainingStore afterCrash(folder.path(), qz.path());
    EXPECT_EQ("cycling", afterCrash.info(afterCrash.recover()).device.toStdString());
}

TEST_F(MobeatzTrainingStoreTest, KeepsPausesPlanAndVorlageInACrash) {
    QString templateId;
    {
        TrainingStore store(folder.path(), qz.path());
        templateId = storeTraining(store, evening.addDays(-1));
        StaticTrainer trainer(100, 120, 60, 6);
        LiveState live;
        ASSERT_TRUE(live.templateTraining()->load(store.load(templateId)));
        ASSERT_EQ(QString(), BodyData().saveFtp("210"));
        qint64 now = QDateTime::currentMSecsSinceEpoch() - 60000;
        const auto track = [&](int second) {
            trainer.setSeconds(second);
            live.update(&trainer);
            store.track(live, QString(), {}, QStringLiteral("intervall-30"), now += 1000);
        };
        for (int i = 0; i < 10; i++)
            track(i);
        trainer.setPaused(true);
        for (int i = 0; i < 20; i++)
            track(9);
        trainer.setPaused(false);
        track(10);
        exported("0QZ-backup-x.fit", trainingLines(evening, 600));
    }
    TrainingStore store(folder.path(), qz.path());
    ASSERT_FALSE(store.recoverable().isEmpty());
    QSignalSpy finished(&store, &TrainingStore::finished), recovered(&store, &TrainingStore::recovered);
    store.recover();
    EXPECT_EQ(0, finished.size()); // what is set now belongs to the training that may be running
    ASSERT_EQ(1, recovered.size());
    const TrainingInfo info = store.info(recovered.at(0).at(0).toString());
    EXPECT_EQ("intervall-30", info.plan.toStdString());
    EXPECT_EQ(templateId, info.templateId);
    EXPECT_EQ(210, info.ftp);
    ASSERT_EQ(1, info.pauses.size());
    EXPECT_EQ(9, info.pauses.at(0).second);
    EXPECT_EQ(20, info.pauses.at(0).duration);
}

// A Standardtest changes its text with every second
TEST_F(MobeatzTrainingStoreTest, WritesAChangingPlanOnceAMinute) {
    TrainingStore store(folder.path(), qz.path());
    StaticTrainer trainer(100, 120, 60, 6);
    LiveState live;
    qint64 now = 1800000000000;
    const auto stored = [this] {
        QString plan;
        {
            QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "check");
            database.setDatabaseName(folder.filePath("mobeatz.sqlite"));
            database.open();
            QSqlQuery query("SELECT plan FROM running", database);
            plan = query.next() ? query.value(0).toString() : QString();
        }
        QSqlDatabase::removeDatabase("check");
        return plan;
    };
    for (int i = 0; i <= 130; i++, now += 1000) {
        trainer.setSeconds(i);
        live.update(&trainer);
        store.track(live, QString(), {}, QStringLiteral("standardtest-8 %1").arg(i), now);
        if (i == 50)
            EXPECT_EQ("standardtest-8 1", stored().toStdString());
    }
    EXPECT_EQ("standardtest-8 121", stored().toStdString());
}

TEST_F(MobeatzTrainingStoreTest, OffersTheTrainingOfACrash) {
    settings.qsettings.setValue(HeartZones::maximumKey, 200);
    settings.qsettings.sync();
    const QList<SessionLine> before = trainingLines(evening.addSecs(-1000), 300), cut = trainingLines(evening, 600);
    LiveState live;
    {
        TrainingStore store(folder.path(), qz.path());
        EXPECT_TRUE(store.recoverable().isEmpty());
        trainWith(store, live);
        store.finish(exported("fit/a.fit", before));
        live.clear();
        trainWith(store, live, false, recordings.filePath("1.mobraw"));
        // the two backups of QZ, the newer one was cut off
        exported("0QZ-backup-x.fit", cut.mid(0, 540));
        const QString broken = exported("1QZ-backup-x.fit", cut);
        QFile(broken).resize(1000);
        // from the training before, in the folder all the same
        exported("0QZ-backup-w.fit", before);
    }
    settings.qsettings.setValue(HeartZones::maximumKey, 150);
    settings.qsettings.sync();
    QString id;
    {
        TrainingStore store(folder.path(), qz.path());
        EXPECT_EQ(540, store.recoverable()["seconds"].toInt());
        EXPECT_EQ("Training vom 21. Dezember 2026, 18:30", store.recoverable()["title"].toString().toStdString());
        EXPECT_EQ(1, store.all().size());
        QSignalSpy finished(&store, &TrainingStore::recovered);
        store.recover();
        ASSERT_EQ(1, finished.size());
        id = finished.at(0).at(0).toString();
        EXPECT_TRUE(store.recoverable().isEmpty());
        EXPECT_EQ(540, store.load(id).power.size());
        EXPECT_EQ(QVector<int>({100, 120, 140, 160, 180}), store.info(id).zoneLimits);
        EXPECT_EQ(QStringList({"1.mobraw"}), store.info(id).recordings);
    }
    TrainingStore store(folder.path(), qz.path());
    EXPECT_TRUE(store.recoverable().isEmpty());
    EXPECT_EQ(2, store.all().size());
}

TEST_F(MobeatzTrainingStoreTest, TakesANoAlsoDuringTheNextTraining) {
    LiveState live;
    {
        TrainingStore store(folder.path(), qz.path());
        trainWith(store, live);
        exported("0QZ-backup-x.fit", trainingLines(evening, 600));
    }
    { // a second crash before the first backup
        TrainingStore store(folder.path(), qz.path());
        trainWith(store, live);
    }
    {
        TrainingStore store(folder.path(), qz.path());
        ASSERT_FALSE(store.recoverable().isEmpty());
        // trains before the answer
        live.clear();
        trainWith(store, live);
        exported("0QZ-backup-y.fit", trainingLines(evening.addDays(1), 700)); // of the running one
        store.discardRecoverable();
        EXPECT_TRUE(store.recoverable().isEmpty());
        store.finish(exported("fit/a.fit", trainingLines(evening.addDays(1), 700)));
    }
    TrainingStore store(folder.path(), qz.path());
    EXPECT_TRUE(store.recoverable().isEmpty());
    EXPECT_EQ(1, store.all().size());
}

TEST_F(MobeatzTrainingStoreTest, OffersTwoCrashesOneAfterTheOther) {
    LiveState live;
    for (int day = 0; day < 2; day++) {
        TrainingStore store(folder.path(), qz.path());
        trainWith(store, live);
        exported(day == 0 ? "0QZ-backup-x.fit" : "0QZ-backup-y.fit", trainingLines(evening.addDays(day), 600 + day));
    }
    TrainingStore store(folder.path(), qz.path());
    EXPECT_EQ(600, store.recoverable()["seconds"].toInt());
    store.recover();
    EXPECT_EQ(601, store.recoverable()["seconds"].toInt());
    store.recover();
    EXPECT_TRUE(store.recoverable().isEmpty());
    EXPECT_EQ(2, store.all().size());
}

TEST_F(MobeatzTrainingStoreTest, OffersNothingWhenNoBackupWasWritten) {
    LiveState live;
    exported("0QZ-backup-old.fit", trainingLines(evening, 600));
    QFile old(qz.filePath("0QZ-backup-old.fit"));
    ASSERT_TRUE(old.open(QIODevice::ReadWrite));
    ASSERT_TRUE(old.setFileTime(QDateTime::currentDateTime().addDays(-1), QFileDevice::FileModificationTime));
    old.close();
    { trainWith(*std::make_unique<TrainingStore>(folder.path(), qz.path()), live); }
    EXPECT_TRUE(TrainingStore(folder.path(), qz.path()).recoverable().isEmpty());
}

TEST_F(MobeatzTrainingStoreTest, DeletesTheTrainingAndLeavesTheRecording) {
    const QList<SessionLine> lines = trainingLines(evening, 600);
    TrainingStore store(folder.path(), qz.path());
    LiveState live;
    QFile recording(recordings.filePath("1.mobraw"));
    ASSERT_TRUE(recording.open(QIODevice::WriteOnly));
    trainWith(store, live, false, recording.fileName());
    exported("0QZ-backup-x.fit", lines);
    exported("1QZ-backup-y.fit", trainingLines(evening.addDays(1), 100));
    const QString id = store.finish(exported("fit/a.fit", lines));
    EXPECT_EQ(1, store.details(id)["recordings"].toInt());

    ASSERT_TRUE(store.remove(id, false));
    EXPECT_EQ(0, store.all().size());
    EXPECT_EQ(0, filesOfTrainings());
    EXPECT_FALSE(QFile::exists(qz.filePath("fit/a.fit")));
    EXPECT_FALSE(QFile::exists(qz.filePath("0QZ-backup-x.fit")));
    EXPECT_TRUE(QFile::exists(qz.filePath("1QZ-backup-y.fit")));
    EXPECT_TRUE(recording.exists());
    EXPECT_FALSE(store.remove(id, false));

    // QZ exports the same training once more when it quits
    EXPECT_EQ(QString(), store.finish(exported("fit/b.fit", lines)));
    EXPECT_EQ(0, store.all().size());
}

TEST_F(MobeatzTrainingStoreTest, DeletesTheRecordingTooWhenAsked) {
    TrainingStore store(folder.path(), qz.path());
    LiveState live;
    QFile recording(recordings.filePath("1.mobraw"));
    ASSERT_TRUE(recording.open(QIODevice::WriteOnly));
    trainWith(store, live, false, recording.fileName());
    const QString id = storeTraining(store, evening);
    ASSERT_TRUE(store.remove(id, true));
    EXPECT_FALSE(recording.exists());
    EXPECT_EQ(0, store.all().size());
}

TEST_F(MobeatzTrainingStoreTest, ExtendsAnOlderDatabaseWithoutLoss) {
    {
        TrainingStore store(folder.path());
        store.edit(storeTraining(store, evening), {{"note", "alt"}});
    }
    QVector<QStringList> steps = TrainingStore::schema();
    const int now = steps.size();
    steps.append(QStringList{"ALTER TABLE trainings ADD COLUMN later TEXT NOT NULL DEFAULT 'x'"});
    QVector<QStringList> broken = steps;
    broken.append(QStringList{"ALTER TABLE trainings ADD COLUMN half TEXT", "no sql"});
    {
        QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "migration");
        database.setDatabaseName(folder.filePath("mobeatz.sqlite"));
        ASSERT_TRUE(database.open());
        ASSERT_TRUE(TrainingStore::migrate(database, steps));
        EXPECT_FALSE(TrainingStore::migrate(database, broken)); // nothing of it stays
        QSqlQuery query("SELECT note, later FROM trainings", database);
        ASSERT_TRUE(query.next());
        EXPECT_EQ("alt", query.value(0).toString().toStdString());
        EXPECT_EQ("x", query.value(1).toString().toStdString());
        EXPECT_FALSE(QSqlQuery(database).exec("SELECT half FROM trainings"));
        query.exec("PRAGMA user_version");
        ASSERT_TRUE(query.next());
        EXPECT_EQ(now + 1, query.value(0).toInt());
    }
    QSqlDatabase::removeDatabase("migration");
    // an older app on the newer database
    TrainingStore store(folder.path());
    ASSERT_EQ(1, store.all().size());
    EXPECT_EQ("alt", store.all().at(0).note.toStdString());
    EXPECT_NE(QString(), storeTraining(store, evening.addDays(1)));
}

TEST_F(MobeatzTrainingStoreTest, TakesOverWhatBuild41HasStored) {
    settings.qsettings.setValue("mobeatz/time_window", 900);
    QString id;
    TrainingInfo before;
    {
        TrainingStore store(folder.path());
        id = storeTraining(store, evening);
        store.edit(id, {{"name", "Hügel"}, {"kind", "intervall"}, {"tags", "Musik"}, {"note", "gut"}, {"effort", 7}});
        store.correct(id, 0.5, 1);
        store.set(id, {{"transfer_state", "sent"}, {"pauses", "312 45"}, {"plan", "p"}});
        store.remove(storeTraining(store, evening.addDays(1)), false);
        before = store.info(id);
    }
    ASSERT_NO_FATAL_FAILURE(leaveAsBuild41(folder.path()));

    TrainingStore store(folder.path());
    ASSERT_EQ(1, store.all().size());
    const TrainingInfo info = store.info(id);
    EXPECT_TRUE(std::isnan(info.heartRecovery)); // not 0, nobody has measured it
    EXPECT_EQ(0, info.ftp);
    EXPECT_EQ(before.name, info.name);
    EXPECT_EQ(before.kind, info.kind);
    EXPECT_EQ(before.tags, info.tags);
    EXPECT_EQ(before.note, info.note);
    EXPECT_EQ(7, info.effort);
    EXPECT_EQ(50, info.averagePower);
    EXPECT_EQ("sent", info.transferState.toStdString());
    EXPECT_EQ(1, info.pauses.size());
    EXPECT_EQ(before.zoneLimits, info.zoneLimits);
    EXPECT_TRUE(store.load(id).isValid());
    EXPECT_EQ(QString(), storeTraining(store, evening.addDays(1))); // deleted stays deleted
    EXPECT_EQ(900, settings.qsettings.value("mobeatz/time_window").toInt());
    EXPECT_TRUE(store.set(id, {{"heart_recovery", 0}}));
    EXPECT_EQ(0, store.info(id).heartRecovery);
    EXPECT_NE(QString(), storeTraining(store, evening.addDays(2)));
}

// A Matrix whose levels were stored in tenths, until the drivers converted them
TEST_F(MobeatzTrainingStoreTest, ShowsTenfoldLevelsOfOldTrainingsAsOnTheTrainer) {
    const auto levels = [](int first, int second) {
        return [=](int i) { return TrainingSecond{100, 120, 60, double(i < 300 ? first : second)}; };
    };
    QString tenfold, single, low, cycling;
    {
        TrainingStore store(folder.path());
        tenfold = storeTraining(store, evening, 600, levels(80, 110));
        single = storeTraining(store, evening.addDays(1), 600, levels(30, 41));
        low = storeTraining(store, evening.addDays(2), 600, levels(10, 20));
        QTemporaryDir other;
        const QString ride = other.filePath("ride.fit");
        qfit::save(ride, trainingLines(evening.addDays(3), 600, levels(30, 40)), BIKE);
        cycling = store.finish(ride);
    }
    const auto content = [this](const QString &id) {
        QFile file(folder.filePath("Trainings/" + id + ".fit"));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const QByteArray before = content(tenfold);
    ASSERT_FALSE(before.isEmpty());
    ASSERT_NO_FATAL_FAILURE(leaveAsBuild41(folder.path()));

    TrainingStore store(folder.path());
    const Training training = store.load(tenfold);
    EXPECT_DOUBLE_EQ(8, training.resistance.at(0));
    EXPECT_DOUBLE_EQ(11, training.resistance.at(599));
    EXPECT_DOUBLE_EQ(100, training.power.at(0));
    EXPECT_DOUBLE_EQ(9.5, store.details(tenfold)["averageResistance"].toDouble());
    EXPECT_DOUBLE_EQ(11, store.details(tenfold)["resistance"].toList().constLast().toDouble());
    EXPECT_EQ(before, content(tenfold));

    EXPECT_DOUBLE_EQ(41, store.load(single).resistance.at(599)) << "41 is no tenfold level";
    EXPECT_DOUBLE_EQ(20, store.load(low).resistance.at(599)) << "a trainer has these levels";
    EXPECT_DOUBLE_EQ(40, store.load(cycling).resistance.at(599)) << "bikes have levels up to 100";
}

// Another trainer with more levels, held at 40 for the whole training
TEST_F(MobeatzTrainingStoreTest, KeepsTheLevelsOfNewTrainingsWhateverTheyAre) {
    const auto held = [](int) { return TrainingSecond{100, 120, 60, 40}; };
    QString id;
    {
        TrainingStore store(folder.path());
        id = storeTraining(store, evening, 600, held);
        EXPECT_DOUBLE_EQ(40, store.load(id).resistance.at(0));
    }
    TrainingStore store(folder.path());
    EXPECT_DOUBLE_EQ(40, store.load(id).resistance.at(0));
}

// The database of QZ from before workout_name and the later columns, in the same folder
TEST_F(MobeatzTrainingStoreTest, LeavesTheHistoryOfQzUsable) {
    const QString path = folder.filePath("ddb.sqlite");
    {
        QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "old");
        database.setDatabaseName(path);
        ASSERT_TRUE(database.open());
        QSqlQuery query(database);
        ASSERT_TRUE(query.exec("CREATE TABLE workouts (id INTEGER PRIMARY KEY AUTOINCREMENT, file_hash TEXT UNIQUE,"
                               "file_path TEXT, sport_type INTEGER, start_time DATETIME, end_time DATETIME, total_time INTEGER,"
                               "total_distance REAL, total_calories INTEGER, avg_heart_rate INTEGER, max_heart_rate INTEGER,"
                               "avg_cadence INTEGER, max_cadence INTEGER, avg_speed REAL, max_speed REAL, avg_power INTEGER,"
                               "max_power INTEGER, total_ascent REAL, total_descent REAL, avg_stride_length REAL,"
                               "total_strides INTEGER, processed_at DATETIME DEFAULT CURRENT_TIMESTAMP)"));
        ASSERT_TRUE(query.exec("INSERT INTO workouts (file_hash, file_path, total_time) VALUES ('h', 'fit/old.fit', 1234)"));
    }
    QSqlDatabase::removeDatabase("old");

    TrainingStore store(folder.path(), folder.path());
    const QString file = exported("fit/a.fit", trainingLines(evening, 600));
    ASSERT_NE(QString(), store.finish(file));
    {
        FitDatabaseProcessor processor(path);
        QSignalSpy processed(&processor, &FitDatabaseProcessor::fileProcessed);
        processor.processFile(file);
        EXPECT_EQ(1, processed.size());
    }
    {
        QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "check");
        database.setDatabaseName(path);
        ASSERT_TRUE(database.open());
        QSqlQuery query("SELECT total_time, workout_name FROM workouts ORDER BY id", database);
        ASSERT_TRUE(query.next());
        EXPECT_EQ(1234, query.value(0).toInt());
        ASSERT_TRUE(query.next());
        EXPECT_FALSE(query.value(1).toString().isEmpty());
        EXPECT_FALSE(query.next());
    }
    QSqlDatabase::removeDatabase("check");
    EXPECT_EQ(1, store.all().size());
}

} // namespace

TEST_F(MobeatzTrainingStoreTest, HasTheCurveOfEveryTrainingWithPulseAndPower) {
    TrainingStore store(folder.path());
    const QDateTime start(QDate(2026, 11, 1), QTime(18, 0));
    const QString id = storeTraining(store, start, 1800, [](int) { return TrainingSecond{100, 120, 60, 6}; });
    store.set(id, {{"simulated", 1}, {"power_factor", 1.5}});
    const QVariantMap curve = store.details(id)["curve"].toMap();
    EXPECT_NEAR(120, curve["pulseAtPower"].toDouble(), 0.01); // 150 W with the correction
    EXPECT_NEAR(0, curve["drop"].toDouble(), 0.01);
    const QString without = storeTraining(store, start.addDays(1), 1800, [](int) { return TrainingSecond{100, 0, 60, 6}; });
    EXPECT_TRUE(store.details(without)["curve"].toMap().isEmpty());
}
