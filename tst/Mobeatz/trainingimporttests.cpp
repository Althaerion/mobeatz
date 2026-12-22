#include "Tools/testsettings.h"
#include "rawrecorder.h"
#include "trainingfiles.h"
#include "trainingimport.h"
#include "trainingstore.h"

#include <QSignalSpy>
#include <QTest>
#include <gtest/gtest.h>

namespace {

const QDateTime evening(QDate(2026, 11, 10), QTime(18, 30));

class MobeatzTrainingImportTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTrainingImport")};
    QTemporaryDir folder, qz, recordings;
    std::unique_ptr<TrainingStore> store;

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        RawRecorder::setFolder(recordings.path());
        store = std::make_unique<TrainingStore>(folder.path(), qz.path());
    }
    void TearDown() override { RawRecorder::setFolder(QString()); }

    QString exported(const QString &name, const QDateTime &start, int seconds = 600) {
        return writeTraining(qz.filePath(name), trainingLines(start, seconds));
    }
    QString broken(const QString &name) {
        const QString path = exported(name, evening.addDays(3));
        QFile file(path);
        EXPECT_TRUE(file.resize(file.size() / 2));
        return path;
    }
    static QByteArray bytes(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    QVariantMap import(const QStringList &files, const QString &device = QStringLiteral("crosstrainer")) {
        TrainingImport *importer = store->importer();
        importer->start(files, device);
        EXPECT_TRUE(QTest::qWaitFor([importer] { return !importer->running(); }, 20000));
        return importer->result();
    }
};

TEST_F(MobeatzTrainingImportTest, BringsInTrainingsAsCrosstrainerWithoutAskingForEntries) {
    QSignalSpy finished(store.get(), &TrainingStore::finished);
    const QString a = exported("a.fit", evening), b = exported("b.fit", evening.addDays(1));
    const QByteArray original = bytes(a);

    const QVariantMap result = import({a, b});

    EXPECT_EQ(2, result["added"].toInt());
    ASSERT_EQ(2, store->all().size());
    EXPECT_EQ("crosstrainer", store->all().at(0).device.toStdString());
    EXPECT_EQ(600, store->load(store->all().at(0).id).power.size());
    EXPECT_EQ(0, finished.size()); // nobody has just trained
    EXPECT_EQ(original, bytes(a));
}

TEST_F(MobeatzTrainingImportTest, CountsItsProgress) {
    TrainingImport *importer = store->importer();
    QVector<int> done;
    QObject::connect(importer, &TrainingImport::changed, [&] { done.append(importer->done()); });
    importer->start({exported("a.fit", evening), exported("b.fit", evening.addDays(1))}, "crosstrainer");

    EXPECT_TRUE(importer->running());
    EXPECT_EQ(2, importer->total());
    EXPECT_EQ(0, importer->done());
    ASSERT_TRUE(QTest::qWaitFor([importer] { return !importer->running(); }, 20000));
    EXPECT_TRUE(done.contains(1));
    EXPECT_EQ(2, importer->done());
}

TEST_F(MobeatzTrainingImportTest, KnowsExportAndBackupOfATrainingAsOne) {
    const QList<SessionLine> lines = trainingLines(evening, 600);
    const QString backup = writeTraining(qz.filePath("0QZ-backup-x.fit"), lines.mid(0, 540));
    const QString full = writeTraining(qz.filePath("export.fit"), lines);

    const QVariantMap result = import({backup, full});

    EXPECT_EQ(1, result["added"].toInt());
    EXPECT_EQ(1, result["duplicates"].toInt());
    ASSERT_EQ(1, store->all().size());
    EXPECT_EQ(600, store->all().at(0).seconds); // the longest counts

    const QVariantMap again = import({full});
    EXPECT_EQ(0, again["added"].toInt());
    EXPECT_EQ(1, again["duplicates"].toInt());
}

TEST_F(MobeatzTrainingImportTest, SkipsDamagedFilesAndNamesThem) {
    QList<SessionLine> still = trainingLines(evening.addDays(5), 60, [](int) { return TrainingSecond{0, 80, 0, 6}; });

    const QVariantMap result =
        import({broken("half.fit"), writeTraining(qz.filePath("still.fit"), still), exported("good.fit", evening),
                qz.filePath("gone.fit")});

    EXPECT_EQ(1, result["added"].toInt());
    EXPECT_EQ(QStringList({"half.fit", "gone.fit"}), result["damaged"].toStringList());
    EXPECT_EQ(1, result["empty"].toInt());
}

TEST_F(MobeatzTrainingImportTest, AsksBeforeItBringsDeletedTrainingsBack) {
    const QString a = exported("a.fit", evening);
    import({a});
    ASSERT_TRUE(store->remove(store->all().at(0).id, false));

    const QVariantMap result = import({a, exported("b.fit", evening.addDays(1))});
    EXPECT_EQ(1, result["added"].toInt());
    EXPECT_EQ(1, result["deleted"].toInt());
    ASSERT_EQ(1, store->all().size());

    store->importer()->restoreDeleted();
    ASSERT_TRUE(QTest::qWaitFor([this] { return !store->importer()->running(); }, 20000));
    EXPECT_EQ(2, store->all().size());
    EXPECT_EQ(2, store->importer()->result()["added"].toInt());
    EXPECT_EQ(0, store->importer()->result()["deleted"].toInt());
}

TEST_F(MobeatzTrainingImportTest, KeepsTheDeviceThePersonNamed) {
    import({exported("a.fit", evening)}, "laufband");
    const QString id = store->all().at(0).id;
    EXPECT_EQ("laufband", store->info(id).device.toStdString());

    EXPECT_TRUE(store->edit(id, {{"device", "crosstrainer"}}));
    EXPECT_EQ("crosstrainer", store->info(id).device.toStdString());
    EXPECT_FALSE(store->edit(id, {{"device", "ruder"}}));
}

TEST_F(MobeatzTrainingImportTest, NeverDeletesAFileItImported) {
    const QString backup = exported("0QZ-backup-x.fit", evening);
    import({backup});

    ASSERT_TRUE(store->remove(store->all().at(0).id, true));

    EXPECT_TRUE(QFile::exists(backup));
}

TEST_F(MobeatzTrainingImportTest, RemovesTheCopiesItWasGivenOnce) {
    QTemporaryDir copies;
    copies.setAutoRemove(false);
    const QString a = writeTraining(copies.filePath("a.fit"), trainingLines(evening, 600));

    TrainingImport *importer = store->importer();
    importer->start({a}, "crosstrainer", copies.path());
    ASSERT_TRUE(QTest::qWaitFor([importer] { return !importer->running(); }, 20000));
    importer->close();

    EXPECT_FALSE(QDir(copies.path()).exists());
    EXPECT_EQ(600, store->load(store->all().at(0).id).power.size());
    EXPECT_TRUE(importer->result().isEmpty());
}

class MobeatzCorrectionTest : public MobeatzTrainingImportTest {
  protected:
    QString doubled() {
        return storeTraining(*store, evening, 600, [](int) { return TrainingSecond{300, 130, 100, 6}; });
    }
};

TEST_F(MobeatzCorrectionTest, ShowsWhatFactorsWouldDoWithoutApplyingThem) {
    const QString id = doubled();

    const QVariantMap preview = store->preview(id, 0.5, 0.6);

    EXPECT_EQ(300, preview["averagePowerBefore"].toDouble());
    EXPECT_EQ(150, preview["averagePower"].toDouble());
    EXPECT_EQ(150, preview["highestPower"].toDouble());
    EXPECT_EQ(100, preview["averageCadenceBefore"].toDouble());
    EXPECT_EQ(60, preview["averageCadence"].toDouble());
    EXPECT_NEAR(150.0 / 130, preview["efficiency"].toDouble(), 1e-9);
    EXPECT_EQ(150, preview["power"].toList().at(0).toDouble());
    EXPECT_EQ(300, store->info(id).averagePower);

    // Every tap on a factor asks again: the file is not read again for that
    QFile file(folder.filePath("Trainings/" + id + ".fit"));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.close();
    EXPECT_EQ(240, store->preview(id, 0.8, 1)["averagePower"].toDouble());
}

TEST_F(MobeatzCorrectionTest, AppliesCorrectionsEverywhereAndTakesThemBack) {
    const QString id = doubled();
    const QString file = folder.filePath("Trainings/" + id + ".fit");
    const QByteArray original = bytes(file);

    ASSERT_TRUE(store->correct(id, 0.5, 0.6));

    EXPECT_EQ(150, store->info(id).averagePower);
    EXPECT_EQ(150, store->load(id).power.at(0));
    EXPECT_EQ(60, store->load(id).cadence.at(0));
    EXPECT_EQ(150, store->find({})[0].toMap()["averagePower"].toDouble());
    EXPECT_TRUE(store->details(id)["corrected"].toBool());
    EXPECT_EQ(0.5, store->details(id)["powerFactor"].toDouble());
    EXPECT_EQ(original, bytes(file));
    // the preview starts from the file, not from what is corrected already
    EXPECT_EQ(300, store->preview(id, 1, 1)["averagePower"].toDouble());

    ASSERT_TRUE(store->correct(id, 1, 1));
    EXPECT_EQ(300, store->info(id).averagePower);
    EXPECT_FALSE(store->details(id)["corrected"].toBool());
}

TEST_F(MobeatzCorrectionTest, RefusesFactorsThatMakeNoSense) {
    const QString id = doubled();
    EXPECT_FALSE(store->correct(id, 0, 1));
    EXPECT_FALSE(store->correct(id, 1, -2));
    EXPECT_FALSE(store->correct(id, 100, 1));
    EXPECT_EQ(300, store->info(id).averagePower);
}

TEST_F(MobeatzCorrectionTest, ExcludesATrainingFromComparisonsAndTakesItBack) {
    const QString id = doubled();

    ASSERT_TRUE(store->exclude(id, true));
    EXPECT_TRUE(store->info(id).excluded);
    EXPECT_TRUE(store->find({})[0].toMap()["excluded"].toBool());

    ASSERT_TRUE(store->exclude(id, false));
    EXPECT_FALSE(store->info(id).excluded);
}

} // namespace
