#include "Tools/testsettings.h"
#include "backup.h"
#include "devices/bluetooth.h"
#include "mobeatzapp.h"
#include "rawrecorder.h"
#include "screenshot.h"
#include "shell.h"
#include "trainingfiles.h"

#include <gtest/gtest.h>

namespace {

const QDateTime evening(QDate(2026, 11, 10), QTime(18, 30));

/** The page of the Datensicherung and the hint in the menu, in the whole app. */
class MobeatzBackupPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzBackupPage")};
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    QTemporaryDir folder, files;
    std::unique_ptr<TrainingStore> store;
    std::unique_ptr<MobeatzApp> app;

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        manager.homeformLoaded = true;
        store = std::make_unique<TrainingStore>(folder.path());
        app = std::make_unique<MobeatzApp>(&manager);
        app->setTrainings(store.get());
        app->functions()->skip();
    }
    Backup *backup() { return app->backup(); }
    QString path(const char *name) const { return files.filePath(name); }
    void wait() { ASSERT_TRUE(QTest::qWaitFor([this] { return !backup()->busy(); }, 20000)); }
    static void openPage(Shell &shell) {
        shell.click("menuButton");
        shell.click("menu_settings");
        shell.click("backupButton");
        ASSERT_TRUE(shell["backupPage"]);
    }
    static bool shown(const Shell &shell, const char *name) { return shell[name] && shell[name]->isVisible(); }
};

} // namespace

TEST_F(MobeatzBackupPageTest, TheMenuSaysWhenThreeTrainingsAreNotSaved) {
    storeTraining(*store, evening);
    storeTraining(*store, evening.addDays(1));
    {
        Shell shell(*app, QSize(427, 952));
        shell.click("menuButton");
        EXPECT_FALSE(shown(shell, "backupHint"));
    }
    storeTraining(*store, evening.addDays(2)); // without the start page, that would ask for its name
    Shell shell(*app, QSize(427, 952));
    shell.click("menuButton");
    EXPECT_TRUE(shown(shell, "backupHint"));
    EXPECT_EQ("3 Trainings nicht gesichert", shell.text("backupHint").toStdString());

    backup()->save(path("a.mobeatz"), [](const QString &) { return false; });
    wait();
    EXPECT_TRUE(shown(shell, "backupHint")); // nothing has arrived
    shell.click("backupHint");
    ASSERT_TRUE(shell["backupPage"]);
    EXPECT_TRUE(shell.text("saveResult").contains("nicht gesichert"));
    EXPECT_TRUE(backup()->property("saving").toBool()); // what failed, whatever the text says

    backup()->save(path("a.mobeatz"));
    wait();
    EXPECT_TRUE(shell.text("saveResult").contains("3 Trainings")) << shell.text("saveResult").toStdString();
    shell.click("closeButton");
    shell.click("menuButton");
    EXPECT_FALSE(shown(shell, "backupHint"));
}

TEST_F(MobeatzBackupPageTest, SaysWhatIsInTheFileAndWhatNeverIs) {
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        Shell shell(*app, size);
        openPage(shell);
        EXPECT_TRUE(shell.text("backupContent").contains("Rohdaten"));
        EXPECT_TRUE(shell.text("backupWithout").contains("Passwörter"));
        EXPECT_TRUE(shown(shell, "saveButton"));
        EXPECT_TRUE(shown(shell, "chooseBackupButton"));
        EXPECT_FALSE(shown(shell, "restoreButton"));
    }
}

TEST_F(MobeatzBackupPageTest, RestoresAfterShowingWhatIsNew) {
    const QString id = storeTraining(*store, evening);
    storeTraining(*store, evening.addDays(1));
    backup()->save(path("a.mobeatz"));
    wait();
    ASSERT_TRUE(store->remove(id, false));

    Shell shell(*app, QSize(427, 952));
    openPage(shell);
    backup()->open(path("a.mobeatz"));
    wait();
    EXPECT_TRUE(shell.text("backupFound").contains("2 Trainings")) << shell.text("backupFound").toStdString();
    EXPECT_FALSE(shell["withSettings"]->property("checked").toBool()); // only when asked
    EXPECT_FALSE(shell["withDeleted"]->property("checked").toBool());
    EXPECT_TRUE(shown(shell, "withDeleted"));
    shell.click("withDeleted");
    shell.click("withSettings");
    shell.click("restoreButton");
    wait();
    EXPECT_TRUE(shell.text("restoreResult").contains("1 Training")) << shell.text("restoreResult").toStdString();
    EXPECT_TRUE(shell.text("restoreResult").contains("öffne sie neu"));
    EXPECT_TRUE(store->load(id).isValid());

    // Without deleted ones there is no question, and what was ticked before does not count again
    backup()->open(path("a.mobeatz"));
    wait();
    EXPECT_FALSE(shown(shell, "withDeleted"));
    EXPECT_FALSE(shell["withSettings"]->property("checked").toBool());
}

TEST_F(MobeatzBackupPageTest, NamesWhatCouldNotBeRead) {
    storeTraining(*store, evening);
    const QDir recordings(files.path());
    RawRecorder::setFolder(recordings.path());
    for (const char *name : {"a:b.mobraw", "c:d.mobraw"}) { // names that no Datensicherung takes
        QFile file(recordings.filePath(name));
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    }
    Shell shell(*app, QSize(427, 952));
    openPage(shell);
    backup()->save(path("a.mobeatz"));
    wait();
    RawRecorder::setFolder(QString());
    EXPECT_TRUE(shell.text("saveResult").contains("2 Rohdaten-Aufzeichnungen")) << shell.text("saveResult").toStdString();
    EXPECT_FALSE(shell.text("saveResult").contains("Vorgabe"));
}

TEST_F(MobeatzBackupPageTest, ShowsWhyAFileIsRefusedAndForgetsItWithThePage) {
    Shell shell(*app, QSize(952, 427));
    openPage(shell);
    backup()->open(path("missing.mobeatz"));
    wait();
    EXPECT_TRUE(shown(shell, "restoreResult"));
    EXPECT_TRUE(shell.text("restoreResult").contains("nicht lesen"));
    EXPECT_FALSE(shown(shell, "saveResult"));
    EXPECT_EQ(QVariant(false), backup()->property("saving"));
    EXPECT_TRUE(shown(shell, "chooseBackupButton"));
    shell.click("closeButton");
    EXPECT_EQ("", backup()->state().toStdString());
    EXPECT_TRUE(shell["mobeatzSettingsPage"]);
}

TEST_F(MobeatzBackupPageTest, IsPictured) {
    const QString id = storeTraining(*store, evening);
    for (int day = 1; day < 4; day++)
        storeTraining(*store, evening.addDays(day));
    Screenshot screenshot;
    const auto picture = [&](const char *page, const char *name) {
        EXPECT_TRUE(screenshot.save(QUrl(QStringLiteral("qrc:/mobeatz/qml/") + page), name, {{"app", QVariant::fromValue(app.get())}}));
    };
    picture("MainMenu.qml", "menue-nicht-gesichert");
    picture("SettingsPage.qml", "einstellungen-sicherung");
    picture("BackupPage.qml", "sicherung");
    // The page forgets everything when it closes, so each picture gets its state anew
    const auto pictureOf = [&](const std::function<void()> &prepare, const QString &name) {
        for (const auto &way : {std::make_pair(Screenshot::Landscape, "-quer.png"), std::make_pair(Screenshot::Portrait, "-hochkant.png")}) {
            prepare();
            wait();
            const QImage image = screenshot.render(QUrl("qrc:/mobeatz/qml/BackupPage.qml"), way.first, {{"app", QVariant::fromValue(app.get())}});
            EXPECT_FALSE(image.isNull());
            if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
                EXPECT_TRUE(image.save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS")).filePath(name + way.second)));
        }
    };
    pictureOf([&] { backup()->save(path("a.mobeatz")); }, "sicherung-gesichert");
    pictureOf([&] { backup()->save(path("b.mobeatz"), [](const QString &) { return false; }); }, "sicherung-fehler");
    const auto open = [&] {
        store->remove(id, false);
        backup()->open(path("a.mobeatz"));
    };
    pictureOf(open, "wiederherstellen-gefunden");
    pictureOf([&] { backup()->open(path("x.mobeatz")); }, "wiederherstellen-fehler");
    pictureOf([&] {
        open();
        wait();
        backup()->restore(true, true);
    }, "wiederherstellen-fertig");
}
