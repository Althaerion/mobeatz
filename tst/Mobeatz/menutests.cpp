#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "mobeatzapp.h"
#include "rawrecordingstore.h"
#include "screenshot.h"
#include "shell.h"

#include <QDir>
#include <QQmlContext>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTranslator>
#include <functional>
#include <gtest/gtest.h>

/** Menu, wizard and settings page on the start page. */
class MobeatzMenuTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzMenu")};
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    QScopedPointer<MobeatzApp> app;
    QTemporaryDir folder;
    QTranslator german;

    MobeatzMenuTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        manager.homeformLoaded = true;
        app.reset(new MobeatzApp(&manager));
        EXPECT_TRUE(german.load(QStringLiteral(":/translations/translations/qdomyos-zwift_de")));
        QCoreApplication::installTranslator(&german);
    }
    static bool back(const Shell &shell) {
        QVariant handled;
        QMetaObject::invokeMethod(shell.item.data(), "goBack", Q_RETURN_ARG(QVariant, handled));
        return handled.toBool();
    }
    static bool gone(const Shell &shell, const char *name) {
        return QTest::qWaitFor([&] { return !shell[name] || !shell[name]->isVisible(); }, 1000);
    }
    /** All visible items of the menu. */
    static QStringList entries(const Shell &shell) {
        QStringList names;
        std::function<void(QQuickItem *)> collect = [&](QQuickItem *item) {
            if (item->objectName().startsWith("menu_") && item->isVisible())
                names << item->objectName().mid(5);
            for (QQuickItem *child : item->childItems())
                collect(child);
        };
        collect(shell["mainMenu"]);
        return names;
    }
};

TEST_F(MobeatzMenuTest, MenuShowsAtMostSevenEntriesAndOnlyThoseOfFunctionsThatAreOn) {
    QStringList all;
    for (const AppFunction &function : AppFunctions::table())
        all << function.id;
    app->functions()->select(all);
    Shell shell(*app, QSize(427, 952));
    shell.click("menuButton");
    EXPECT_LE(entries(shell).size(), 7);
    EXPECT_TRUE(entries(shell).contains("zones"));
    EXPECT_TRUE(entries(shell).contains("settings"));
    EXPECT_TRUE(back(shell));
    EXPECT_TRUE(gone(shell, "mainMenu"));

    app->functions()->select({"elliptical"});
    shell.click("menuButton");
    EXPECT_FALSE(entries(shell).contains("zones"));
    EXPECT_TRUE(entries(shell).contains("settings"));
}

TEST_F(MobeatzMenuTest, BackClosesOnePageAtATimeAndThenLeavesItToTheApp) {
    app->functions()->skip();
    Shell shell(*app, QSize(952, 427));
    EXPECT_FALSE(back(shell));
    shell.click("menuButton");
    shell.click("menu_zones");
    ASSERT_TRUE(shell["heartZonesPage"]);
    EXPECT_TRUE(back(shell));
    EXPECT_TRUE(gone(shell, "heartZonesPage"));
    EXPECT_FALSE(back(shell));

    shell.click("classicButton");
    EXPECT_TRUE(back(shell));
    EXPECT_TRUE(shell["devicesPage"]);
}

TEST_F(MobeatzMenuTest, TrainerIsAlwaysInTheMenuAndRawRecordingsAreUnderSettings) {
    app->functions()->select({"elliptical"});
    Shell shell(*app, QSize(427, 952));
    shell.click("menuButton");
    EXPECT_TRUE(entries(shell).contains("trainer"));
    EXPECT_FALSE(entries(shell).contains("rawRecordings"));
    shell.click("menu_trainer"); // the start page is the one of the trainers
    EXPECT_TRUE(gone(shell, "mainMenu"));
    EXPECT_TRUE(shell["devicesPage"]);

    RawRecordingStore recordings(folder.path());
    shell.engine.rootContext()->setContextProperty("rawRecordings", &recordings);
    shell.click("menuButton");
    shell.click("menu_settings");
    shell.click("rawRecordingsButton");
    EXPECT_TRUE(shell["rawRecordingsPage"]);
    EXPECT_TRUE(back(shell));
    EXPECT_TRUE(shell["mobeatzSettingsPage"]);
}

TEST_F(MobeatzMenuTest, TheTrainersOpenOverAPauseAndCloseWithTheBackKey) {
    app->functions()->skip();
    Shell shell(*app, QSize(952, 427));
    shell.click("simulationButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->live()->seconds() >= 1; }, 5000));
    manager.device()->setPaused(true);
    ASSERT_TRUE(QTest::qWaitFor([&] { return !app->live()->running(); }, 2000));
    EXPECT_FALSE(shell["devicesPage"]);
    shell.click("menuButton");
    shell.click("menu_trainer");
    ASSERT_TRUE(shell["devicesPage"]);
    EXPECT_TRUE(back(shell));
    EXPECT_FALSE(shell["devicesPage"]);
    EXPECT_FALSE(back(shell));
}

// "Ansichten" and "Ansagen" open over the running training, which goes on, and close back into it
TEST_F(MobeatzMenuTest, ViewsAndAnnouncementsOpenOverTheRunningTraining) {
    app->functions()->skip();
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        Shell shell(*app, size);
        if (!app->live()->running())
            shell.click("simulationButton");
        ASSERT_TRUE(QTest::qWaitFor([&] { return app->live()->running() && app->live()->seconds() >= 1; }, 5000));
        const QVector<std::tuple<const char *, const char *, const char *>> pages{
            {"viewsButton", "viewsPage", "doneButton"}, {"announcementsButton", "announcementsPage", "closeButton"}};
        for (const auto &[entry, name, close] : pages) {
            for (const bool backKey : {false, true}) {
                shell.click("moreButton");
                shell.click(entry);
                ASSERT_TRUE(QTest::qWaitFor([&] { return shell[name] != nullptr; }, 1000)) << name;
                const int before = app->live()->seconds();
                EXPECT_TRUE(QTest::qWaitFor([&] { return app->live()->seconds() > before; }, 3000)) << name;
                EXPECT_TRUE(app->live()->running()) << name;
                if (backKey)
                    EXPECT_TRUE(back(shell));
                else
                    shell.click(close);
                EXPECT_TRUE(QTest::qWaitFor([&] { return !shell[name] && shell["moreButton"]; }, 1000)) << name;
                EXPECT_FALSE(shell["moreMenu"]) << name;
            }
        }
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS")) {
            const QString side = size.width() > size.height() ? QStringLiteral("quer") : QStringLiteral("hochkant");
            const QDir shots(qEnvironmentVariable("MOBEATZ_SHOTS"));
            shell.click("moreButton");
            QTest::qWait(100);
            EXPECT_TRUE(shell.window.grabWindow().save(shots.filePath(QStringLiteral("mehr-training-%1.png").arg(side))));
            shell.click("fieldsButton");
            QTest::qWait(400);
            EXPECT_TRUE(shell.window.grabWindow().save(shots.filePath(QStringLiteral("felder-effekt-%1.png").arg(side))));
        }
    }
}

TEST_F(MobeatzMenuTest, WithoutTheFunctionThereIsNoChoiceOfABelt) {
    app->functions()->skip();
    Shell shell(*app, QSize(427, 952));
    shell.click("beltsTab");
    EXPECT_EQ("Pulsgurt wählen", shell.text("pageTitle"));
    app->functions()->select({"elliptical"}); // resets the belt in the settings of QZ at once
    EXPECT_FALSE(shell["beltsTab"]->isVisible());
    EXPECT_EQ("Trainer wählen", shell.text("pageTitle"));
}

TEST_F(MobeatzMenuTest, WizardAppliesTheChoiceAtTheEnd) {
    Shell shell(*app, QSize(427, 952));
    shell.item->setProperty("firstStart", true); // as main.qml does
    ASSERT_TRUE(shell["wizardPage"]);
    shell.click("function_bike");
    shell.click("nextButton");
    shell.click("function_heartBelt");
    shell.click("nextButton");
    shell.click("function_strava");
    shell.click("nextButton");
    shell.click("nextButton"); // extras, the first start has no beta step
    EXPECT_FALSE(AppFunctions::isOn("bike")); // nothing before the end
    shell.click("nextButton");
    EXPECT_TRUE(gone(shell, "wizardPage"));
    EXPECT_TRUE(AppFunctions::isOn("elliptical"));
    EXPECT_TRUE(AppFunctions::isOn("bike"));
    EXPECT_FALSE(AppFunctions::isOn("heartBelt"));
    EXPECT_TRUE(AppFunctions::isOn("strava"));
    EXPECT_TRUE(AppFunctions::isOn("history"));
    EXPECT_FALSE(app->functions()->firstStart());
}

TEST_F(MobeatzMenuTest, TheBetaStepSwitchesAllOnAndOffAtOnce) {
    app->functions()->skip();
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        Shell shell(*app, size);
        shell.click("menuButton");
        shell.click("menu_settings");
        const auto toBeta = [&shell] {
            shell.click("functionsButton");
            for (int step = 0; step < 4; step++)
                shell.click("nextButton");
        };
        const auto finish = [&shell] {
            shell.click("nextButton"); // body
            shell.click("nextButton");
            EXPECT_TRUE(gone(shell, "wizardPage"));
        };
        toBeta();
        ASSERT_TRUE(shell["function_pulseControl"]);
        EXPECT_FALSE(shell["function_pulseControl"]->property("checked").toBool());
        shell.click("allOnButton");
        EXPECT_TRUE(shell["function_pulseControl"]->property("checked").toBool());
        finish();
        EXPECT_TRUE(AppFunctions::isOn("pulseControl"));
        EXPECT_FALSE(AppFunctions::isOn("bike")) << "only the beta functions";
        toBeta();
        shell.click("allOffButton");
        finish();
        EXPECT_FALSE(AppFunctions::isOn("pulseControl"));
        EXPECT_TRUE(AppFunctions::isOn("elliptical"));
    }
}

TEST_F(MobeatzMenuTest, TheSettingsLeadStraightToTheBetaFunctions) {
    app->functions()->skip();
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        Shell shell(*app, size);
        shell.click("menuButton");
        shell.click("menu_settings");
        shell.click("betaButton");
        ASSERT_TRUE(shell["betaPage"]);
        EXPECT_EQ("Fertig", shell.text("nextButton"));
        EXPECT_FALSE(shell["previousButton"]->isVisible());
        const bool on = shell["function_pulseControl"]->property("checked").toBool();
        shell.click("function_pulseControl");
        shell.click("nextButton");
        EXPECT_TRUE(gone(shell, "betaPage"));
        EXPECT_TRUE(shell["mobeatzSettingsPage"]);
        EXPECT_EQ(!on, AppFunctions::isOn("pulseControl"));
        EXPECT_TRUE(AppFunctions::isOn("elliptical")) << "the other functions stay";

        shell.click("betaButton");
        shell.click("allOnButton");
        EXPECT_TRUE(back(shell)); // leaves without saving
        EXPECT_TRUE(gone(shell, "betaPage"));
        EXPECT_EQ(!on, AppFunctions::isOn("pulseControl"));
    }
}

TEST_F(MobeatzMenuTest, WizardCanBeSkipped) {
    Shell shell(*app, QSize(952, 427));
    shell.item->setProperty("firstStart", true);
    shell.click("function_bike");
    shell.click("cancelButton");
    EXPECT_TRUE(gone(shell, "wizardPage"));
    EXPECT_FALSE(AppFunctions::isOn("bike"));
    EXPECT_FALSE(app->functions()->firstStart());
}

TEST_F(MobeatzMenuTest, CancellingARepeatedWizardKeepsEverything) {
    app->functions()->select({"bike", "strava"});
    QSettings().setValue(QZSettings::strava_upload_mode, "Request");
    Shell shell(*app, QSize(427, 952));
    shell.click("menuButton");
    shell.click("menu_settings");
    shell.click("functionsButton");
    ASSERT_TRUE(shell["wizardPage"]);
    shell.click("function_bike");
    shell.click("nextButton");
    EXPECT_TRUE(back(shell)); // one step
    ASSERT_TRUE(shell["wizardPage"]);
    EXPECT_FALSE(shell["function_bike"]->property("checked").toBool()); // the choice of before
    EXPECT_TRUE(back(shell));
    EXPECT_TRUE(gone(shell, "wizardPage"));
    EXPECT_TRUE(shell["mobeatzSettingsPage"]); // where it was opened
    EXPECT_TRUE(AppFunctions::isOn("bike"));
    EXPECT_EQ("Request", QSettings().value(QZSettings::strava_upload_mode).toString());
}

TEST_F(MobeatzMenuTest, WizardSaysWhatNeedsARestart) {
    app->functions()->select({"elliptical"});
    Shell shell(*app, QSize(427, 952));
    shell.item->setProperty("firstStart", true);
    shell.click("nextButton");
    shell.click("nextButton");
    shell.click("function_virtualDevice");
    shell.click("nextButton");
    shell.click("nextButton");
    shell.click("nextButton");
    shell.click("nextButton");
    ASSERT_TRUE(shell["wizardPage"]);
    EXPECT_TRUE(shell.text("restartText").contains("Zwift und andere Apps"));
    shell.click("nextButton");
    EXPECT_TRUE(gone(shell, "wizardPage"));
}

TEST_F(MobeatzMenuTest, SettingsOpenTheirPageAndSearchOffersToSwitchOn) {
    app->functions()->skip();
    Shell shell(*app, QSize(427, 952));
    QSignalSpy requested(shell.item.data(), SIGNAL(settingRequested(QString)));
    shell.click("menuButton");
    shell.click("menu_settings");
    EXPECT_FALSE(shell["section_Bike Options"]);
    shell.click("section_General Options");
    shell.click("setting_age");
    ASSERT_EQ(1, requested.size());
    EXPECT_EQ("age", requested.takeFirst().at(0).toString());

    shell.type("searchField", "strava upload");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shell["setting_strava_upload_mode"] != nullptr; }, 2000));
    shell.click("setting_strava_upload_mode");
    EXPECT_EQ(0, requested.size()); // off: there is nothing to open
    shell.click("switchOn_strava_upload_mode");
    EXPECT_TRUE(AppFunctions::isOn("strava"));
    EXPECT_TRUE(AppFunctions::isOn("history"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return shell["setting_strava_upload_mode"] != nullptr; }, 2000));
    shell.click("setting_strava_upload_mode");
    EXPECT_EQ(1, requested.size());

    EXPECT_TRUE(back(shell)); // the search first
    EXPECT_EQ("", shell.text("searchField"));
    EXPECT_TRUE(back(shell));
    EXPECT_TRUE(gone(shell, "mobeatzSettingsPage"));
}

TEST_F(MobeatzMenuTest, IsPictured) {
    Screenshot screenshot;
    RawRecordingStore recordings(folder.path());
    screenshot.engine.rootContext()->setContextProperty("rawRecordings", &recordings);
    const auto picture = [&](const char *page, const char *name, QVariantMap properties) {
        properties["app"] = QVariant::fromValue(app.data());
        EXPECT_TRUE(screenshot.save(QUrl(QStringLiteral("qrc:/mobeatz/qml/") + page), name, properties));
    };
    for (int step = 0; step < 4; step++)
        picture("WizardPage.qml", qPrintable(QStringLiteral("wizard-%1").arg(step + 1)),
                {{"step", step}, {"firstStart", true}});
    picture("BetaPage.qml", "beta", {});
    picture("WizardPage.qml", "wizard-neustart", {{"restart", QStringList{"Peloton", "Zwift und andere Apps"}}});
    picture("MainMenu.qml", "menue", {});
    picture("SettingsPage.qml", "einstellungen", {});
    picture("SettingsPage.qml", "einstellungen-bereich", {{"openSection", "Heart Rate Options"}});
    picture("SettingsPage.qml", "einstellungen-suche", {{"query", "upload"}});
    picture("RawRecordings.qml", "rohdaten", {});
}

TEST_F(MobeatzMenuTest, LeadsToTheSwitchOfTheFloatingWindow) {
    Shell shell(*app, QSize(427, 952));
    shell.click("menuButton");
    shell.click("menu_settings");
    shell.click("backgroundButton");
    ASSERT_TRUE(shell["backgroundPage"]);
    shell.click("windowSwitch");
    EXPECT_TRUE(app->background()->windowOn());
    EXPECT_TRUE(back(shell));
    EXPECT_TRUE(gone(shell, "backgroundPage"));
    EXPECT_TRUE(shell["mobeatzSettingsPage"]);
}
