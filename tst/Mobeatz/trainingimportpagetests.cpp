#include "Tools/testsettings.h"
#include "page.h"
#include "rawrecorder.h"
#include "screenshot.h"
#include "trainingfiles.h"
#include "trainingimport.h"
#include "trainingstore.h"

#include <cmath>

namespace {

const QDateTime evening(QDate(2026, 11, 10), QTime(18, 30));

class MobeatzImportPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzImportPage")};
    QTemporaryDir folder, files, recordings;
    std::unique_ptr<TrainingStore> store;

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        RawRecorder::setFolder(recordings.path());
        store = std::make_unique<TrainingStore>(folder.path());
    }
    void TearDown() override { RawRecorder::setFolder(QString()); }

    static int second(int i) { return 130 + int(20 * std::sin(i / 90.0)); }
    QString doubled() {
        return storeTraining(*store, evening, 1200, [](int i) {
            return TrainingSecond{300.0 + 60 * std::sin(i / 60.0), double(second(i)), 110, 8};
        });
    }
    QVariantMap open(const QString &id = QString()) {
        return {{"trainings", QVariant::fromValue(store.get())}, {"listOpen", true}, {"shownId", id}};
    }
    void waitForImport() {
        ASSERT_TRUE(QTest::qWaitFor([this] { return !store->importer()->running(); }, 20000));
        QTest::qWait(50);
    }
    static void tap(Page &page, const char *name) {
        QTest::qWait(50); // the layout has settled
        page.click(name);
        QTest::qWait(50);
    }
};

TEST_F(MobeatzImportPageTest, ExplainsTheWayFromQzAndShowsWhatAnImportDid) {
    const QString gone = writeTraining(files.filePath("gone.fit"), trainingLines(evening.addDays(2), 600));
    store->importer()->start({gone}, "crosstrainer");
    waitForImport();
    ASSERT_TRUE(store->remove(store->all().at(0).id, false));
    store->importer()->close();

    for (const QSize &size : {landscape, portrait}) {
        Page page("TrainingsLayer.qml", open(), size);
        tap(page, "importButton");
        EXPECT_TRUE(page.text("importHow").contains("QZ"));
        ASSERT_TRUE(page["pickFolderButton"] && page["pickFilesButton"]);
        EXPECT_TRUE(page["pickFolderButton"]->isVisible());
        EXPECT_TRUE(page["importDevice-crosstrainer"]->property("selected").toBool());
        tap(page, "importDevice-cycling");
        EXPECT_TRUE(page["importDevice-cycling"]->property("selected").toBool());
    }

    Page page("TrainingsLayer.qml", open(), landscape);
    tap(page, "importButton");
    store->importer()->start({gone, writeTraining(files.filePath("new.fit"), trainingLines(evening, 600)),
                              files.filePath("broken.fit")},
                             "crosstrainer");
    waitForImport();
    EXPECT_TRUE(page.text("importResult").contains("1 Training neu")) << page.text("importResult").toStdString();
    EXPECT_TRUE(page.text("importResult").contains("broken.fit"));
    EXPECT_TRUE(page.text("importDeleted").contains("gelöscht"));

    tap(page, "restoreDeletedButton");
    waitForImport();
    EXPECT_EQ(2, store->all().size());
    EXPECT_TRUE(page.text("importResult").contains("2 Trainings neu"));

    tap(page, "closeImportButton");
    EXPECT_FALSE(page["importPage"]);
    EXPECT_TRUE(store->importer()->result().isEmpty());
}

TEST_F(MobeatzImportPageTest, PreviewsACorrectionAppliesItAndTakesItBack) {
    const QString id = doubled();
    for (const QSize &size : {landscape, portrait}) {
        Page page("TrainingsLayer.qml", open(id), size);
        tap(page, "correctButton");
        ASSERT_TRUE(page["correctionPage"]);
        tap(page, "powerFactor-half");
        EXPECT_TRUE(page.text("previewPower").startsWith("3")) << page.text("previewPower").toStdString();
        EXPECT_EQ("0,50", page.text("powerFactorValue").toStdString().substr(std::string("× ").size()));
        EXPECT_FALSE(store->info(id).corrected()); // only shown so far
        tap(page, "cancelCorrectionButton");
        EXPECT_FALSE(page["correctionPage"]);
    }

    Page page("TrainingsLayer.qml", open(id), landscape);
    tap(page, "correctButton");
    tap(page, "powerFactor-half");
    tap(page, "cadenceFactor-less");
    tap(page, "applyCorrectionButton");
    EXPECT_FALSE(page["correctionPage"]);
    EXPECT_DOUBLE_EQ(0.5, store->info(id).powerFactor);
    EXPECT_DOUBLE_EQ(0.95, store->info(id).cadenceFactor);
    EXPECT_EQ("Korrigiert: Watt × 0,50, Tritte × 0,95", page.text("correctedNote").toStdString());

    tap(page, "correctButton");
    tap(page, "resetCorrectionButton");
    EXPECT_FALSE(store->info(id).corrected());
    EXPECT_FALSE(page["correctedNote"]->isVisible());
}

TEST_F(MobeatzImportPageTest, ShowsAndUndoesTheExclusionFromComparisons) {
    const QString id = doubled();
    Page page("TrainingsLayer.qml", open(id), portrait);
    EXPECT_FALSE(page["excludedNote"]->isVisible());

    tap(page, "excludeButton");
    EXPECT_TRUE(store->info(id).excluded);
    EXPECT_TRUE(page["excludedNote"]->isVisible());

    tap(page, "excludeButton");
    EXPECT_FALSE(store->info(id).excluded);
    EXPECT_FALSE(page["excludedNote"]->isVisible());
}

TEST_F(MobeatzImportPageTest, ClosesItsPagesWithTheBackButton) {
    const QString id = doubled();
    Page page("TrainingsLayer.qml", open(), portrait);
    const auto back = [&page] {
        QMetaObject::invokeMethod(page.item.data(), "goBack");
        QTest::qWait(50);
    };
    tap(page, "importButton");
    back();
    EXPECT_FALSE(page["importPage"]);
    EXPECT_TRUE(page["trainingsPage"]);

    page.item->setProperty("shownId", id);
    tap(page, "correctButton");
    back();
    EXPECT_FALSE(page["correctionPage"]);
    EXPECT_TRUE(page["trainingPage"]);
}

TEST_F(MobeatzImportPageTest, TakesScreenshots) {
    const QString id = doubled();
    ASSERT_TRUE(store->correct(id, 0.5, 1));
    ASSERT_TRUE(store->exclude(id, true));
    const QString gone = writeTraining(files.filePath("gone.fit"), trainingLines(evening.addDays(2), 600));
    store->importer()->start({gone}, "crosstrainer");
    waitForImport();
    ASSERT_TRUE(store->remove(store->all().at(0).id, false));
    store->importer()->start({gone, writeTraining(files.filePath("new.fit"), trainingLines(evening.addDays(1), 600)),
                              files.filePath("broken.fit")},
                             "crosstrainer");
    waitForImport();

    Screenshot screenshot;
    const QUrl layer("qrc:/mobeatz/qml/TrainingsLayer.qml");
    const QVariant trainings = QVariant::fromValue(store.get());
    EXPECT_TRUE(screenshot.save(layer, "trainings-marks", {{"trainings", trainings}, {"listOpen", true}}));
    EXPECT_TRUE(screenshot.save(layer, "training-corrected", {{"trainings", trainings}, {"shownId", id}}));
    EXPECT_TRUE(screenshot.save(layer, "correction", {{"trainings", trainings}, {"shownId", id}, {"correctingId", id}}));
    EXPECT_TRUE(screenshot.save(layer, "import", {{"trainings", trainings}, {"listOpen", true}, {"importOpen", true}}));
}

} // namespace
