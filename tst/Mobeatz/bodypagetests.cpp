#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "mobeatzapp.h"
#include "qzsettings.h"
#include "screenshot.h"
#include "shell.h"
#include "testhealthconnect.h"
#include "trainingfiles.h"

#include <QDir>
#include <QGuiApplication>
#include <QJsonArray>
#include <QTemporaryDir>
#include <gtest/gtest.h>

/** Weight, height and sex on the pages, and the reminder of the weight. */
class MobeatzBodyPageTest : public testing::Test {
  protected:
    static constexpr qint64 day = 24LL * 60 * 60 * 1000;
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzBodyPage")};
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    QScopedPointer<MobeatzApp> app;

    MobeatzBodyPageTest() {
        settings.qsettings.clear();
        settings.activate();
        manager.homeformLoaded = true;
        app.reset(new MobeatzApp(&manager));
    }
    /** As main.qml does. */
    static void open(const Shell &shell) { QMetaObject::invokeMethod(shell.item.data(), "appOpened"); }
    static bool shows(const Shell &shell, const char *name) { return shell[name] && shell[name]->isVisible(); }
    static bool gone(const Shell &shell, const char *name) {
        return QTest::qWaitFor([&] { return !shows(shell, name); }, 1000);
    }
    static void tap(Shell &shell, const char *name) {
        QTest::qWait(50); // the layout has settled
        for (QQuickItem *item = shell[name]; item; item = item->parentItem())
            if (item->property("contentY").isValid()) {
                const qreal y = shell[name]->mapToItem(item->childItems().constFirst(), QPointF()).y();
                item->setProperty("contentY", qBound(0.0, y - 60, item->property("contentHeight").toReal() - item->height()));
            }
        shell.click(name);
    }
    static void comeBack() {
        emit qGuiApp->applicationStateChanged(Qt::ApplicationSuspended);
        emit qGuiApp->applicationStateChanged(Qt::ApplicationActive);
    }
    /** The weight was entered so long ago. */
    static void enterWeight(const char *weight, int days) {
        BodyData then([days] { return QDateTime::currentMSecsSinceEpoch() - days * day; });
        ASSERT_EQ(QString(), then.save(weight, "", ""));
    }
};

TEST_F(MobeatzBodyPageTest, TheWeightIsEnteredBesideAgeAndRestingHeartRate) {
    app->functions()->skip();
    Shell shell(*app, QSize(427, 952));
    shell.click("menuButton");
    shell.click("menu_zones");
    EXPECT_EQ("", shell.text("weightField"));
    EXPECT_EQ("fehlt, Mobeatz rechnet mit 75 kg", shell["weightField"]->property("hint").toString());
    EXPECT_EQ("fehlt, Mobeatz rechnet mit 175 cm", shell["heightField"]->property("hint").toString());

    shell.type("weightField", "820");
    shell.click("doneButton");
    ASSERT_TRUE(shell["heartZonesPage"]);
    EXPECT_EQ("Bitte gib dein Gewicht zwischen 30 und 250 kg ein.", shell.text("bodyError"));
    EXPECT_FALSE(QSettings().contains(QZSettings::weight));

    shell.type("weightField", "82,5");
    shell.type("heightField", "183");
    EXPECT_EQ("fehlt, in Watt, für die Farben am Rad", shell["ftpField"]->property("hint").toString());
    shell.type("ftpField", "20");
    shell.click("doneButton");
    EXPECT_EQ("Bitte gib deinen FTP zwischen 50 und 600 Watt ein.", shell.text("bodyError"));
    shell.type("ftpField", "215");
    tap(shell, "sexFemale");
    tap(shell, "interval14");
    if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
        shell.window.grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS")).filePath("koerper-abstand.png"));
    shell.click("doneButton");
    EXPECT_TRUE(gone(shell, "heartZonesPage"));
    EXPECT_DOUBLE_EQ(82.5, QSettings().value(QZSettings::weight).toDouble());
    EXPECT_EQ(183, QSettings().value(QZSettings::height).toInt());
    EXPECT_EQ(215, QSettings().value(QZSettings::ftp).toInt());
    EXPECT_EQ("Female", QSettings().value(QZSettings::sex).toString());
    EXPECT_EQ(14, app->body()->reminderDays());

    shell.click("menuButton");
    shell.click("menu_zones");
    EXPECT_EQ("82,5", shell.text("weightField"));
    EXPECT_EQ("in kg", shell["weightField"]->property("hint").toString());
    tap(shell, "sexFemale"); // off again
    shell.click("doneButton");
    EXPECT_EQ("", app->body()->sex());
}

TEST_F(MobeatzBodyPageTest, TheWizardAsksToo) {
    Shell shell(*app, QSize(427, 952));
    shell.item->setProperty("firstStart", true);
    open(shell);
    EXPECT_FALSE(shows(shell, "weightReminder"));
    for (int i = 0; i < 4; i++)
        shell.click("nextButton");
    shell.type("weightField", "8");
    shell.click("nextButton");
    ASSERT_TRUE(shell["wizardPage"]);
    EXPECT_EQ("Bitte gib dein Gewicht zwischen 30 und 250 kg ein.", shell.text("bodyError"));
    shell.type("weightField", "82");
    shell.click("previousButton");
    shell.click("nextButton");
    EXPECT_EQ("82", shell.text("weightField"));
    EXPECT_EQ("", app->body()->weight()); // nothing before the end
    shell.click("nextButton");
    EXPECT_TRUE(gone(shell, "wizardPage"));
    EXPECT_EQ("82", app->body()->weight());
}

TEST_F(MobeatzBodyPageTest, SkippedInTheWizardItDoesNotAskAtOnceAgain) {
    Shell shell(*app, QSize(427, 952));
    shell.item->setProperty("firstStart", true);
    shell.click("cancelButton");
    EXPECT_TRUE(gone(shell, "wizardPage"));
    comeBack();
    EXPECT_FALSE(shows(shell, "weightReminder"));
}

TEST_F(MobeatzBodyPageTest, SaysThatTheWeightIsMissing) {
    app->functions()->skip();
    Shell shell(*app, QSize(952, 427));
    open(shell);
    ASSERT_TRUE(shows(shell, "weightReminder"));
    EXPECT_EQ("Dein Gewicht fehlt", shell.text("reminderTitle"));
    EXPECT_EQ("Übernehmen", shell.text("reminderAnswer"));
    shell.click("reminderAnswer");
    EXPECT_EQ("Bitte gib dein Gewicht zwischen 30 und 250 kg ein.", shell.text("reminderError"));
    shell.type("reminderField", "82");
    shell.click("reminderAnswer");
    EXPECT_TRUE(gone(shell, "weightReminder"));
    EXPECT_EQ("82", app->body()->weight());
}

TEST_F(MobeatzBodyPageTest, AsksAfterAMonthAlsoWhenTheAppComesBack) {
    app->functions()->skip();
    enterWeight("82", 29);
    Shell shell(*app, QSize(427, 952));
    open(shell);
    EXPECT_FALSE(shows(shell, "weightReminder"));
    enterWeight("83", 31);
    emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive); // only below the notifications
    emit qGuiApp->applicationStateChanged(Qt::ApplicationActive);
    EXPECT_FALSE(shows(shell, "weightReminder"));
    comeBack();
    ASSERT_TRUE(shows(shell, "weightReminder"));
    EXPECT_EQ("Stimmt dein Gewicht noch?", shell.text("reminderTitle"));
    EXPECT_EQ("Stimmt noch", shell.text("reminderAnswer"));
    shell.type("reminderField", "81,5");
    EXPECT_EQ("Übernehmen", shell.text("reminderAnswer"));
    shell.type("reminderField", "83");
    shell.click("reminderAnswer");
    EXPECT_TRUE(gone(shell, "weightReminder"));
    comeBack();
    EXPECT_FALSE(shows(shell, "weightReminder"));

    enterWeight("84", 31);
    QSettings().remove("mobeatz/weight_confirmed");
    comeBack();
    ASSERT_TRUE(shows(shell, "weightReminder"));
    QVariant handled;
    QMetaObject::invokeMethod(shell.item.data(), "goBack", Q_RETURN_ARG(QVariant, handled));
    EXPECT_TRUE(handled.toBool());
    EXPECT_TRUE(gone(shell, "weightReminder"));
    comeBack();
    EXPECT_FALSE(shows(shell, "weightReminder")); // tomorrow
}

TEST_F(MobeatzBodyPageTest, AnUpdateOfTheAppKeepsWhatWasEnteredInQz) {
    app.reset();
    settings.qsettings.clear(); // as build 41 left it
    const QMap<QString, QVariant> before{{QZSettings::weight, 91.3}, {QZSettings::height, 188.0}, {QZSettings::sex, "Female"},
                                         {"mobeatz/wizard_done", true}, {"mobeatz/age", 41}, {"mobeatz/resting_heart_rate", 52}};
    for (auto entry = before.begin(); entry != before.end(); ++entry)
        settings.qsettings.setValue(entry.key(), entry.value());
    app.reset(new MobeatzApp(&manager));
    Shell shell(*app, QSize(427, 952));
    open(shell);
    ASSERT_TRUE(shows(shell, "weightReminder")); // nobody knows how old it is
    EXPECT_EQ("91,3", shell.text("reminderField"));
    shell.click("reminderAnswer");
    EXPECT_TRUE(gone(shell, "weightReminder"));
    shell.click("menuButton");
    shell.click("menu_zones");
    shell.click("doneButton");
    EXPECT_TRUE(gone(shell, "heartZonesPage"));
    for (auto entry = before.begin(); entry != before.end(); ++entry)
        EXPECT_EQ(entry.value().toString(), QSettings().value(entry.key()).toString()) << entry.key().toStdString();
    EXPECT_EQ(0, app->body()->weightChanged());
}

TEST_F(MobeatzBodyPageTest, NeverAsksOverAnotherPage) {
    app->functions()->skip();
    Shell shell(*app, QSize(427, 952));
    shell.click("menuButton");
    shell.click("menu_settings");
    comeBack();
    EXPECT_FALSE(shell["weightReminder"]);
    shell.click("closeButton");
    EXPECT_TRUE(gone(shell, "mobeatzSettingsPage"));
    shell.item->setProperty("classic", true);
    comeBack();
    EXPECT_FALSE(shell["weightReminder"]);
    shell.item->setProperty("classic", false);
    shell.item->setVisible(false); // below a page of QZ
    comeBack();
    EXPECT_FALSE(shell["weightReminder"]);
}

TEST_F(MobeatzBodyPageTest, NeverAsksDuringATraining) {
    app->functions()->skip();
    Shell shell(*app, QSize(952, 427));
    open(shell);
    ASSERT_TRUE(shows(shell, "weightReminder"));
    app->startSimulation(); // a training begins while it is open
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->live()->seconds() >= 1; }, 5000));
    EXPECT_FALSE(shell["weightReminder"]);
    comeBack();
    EXPECT_FALSE(shell["weightReminder"]);
    manager.device()->setPaused(true);
    ASSERT_TRUE(QTest::qWaitFor([&] { return !app->live()->running(); }, 2000));
    comeBack();
    EXPECT_FALSE(shell["weightReminder"]);
}

/** With Health Connect, which answers only with answer(). */
class MobeatzBodySyncPageTest : public MobeatzBodyPageTest {
  protected:
    QTemporaryDir folder;
    TrainingStore store{folder.path()};
    TestHealthConnect health{&store};
    MobeatzBodySyncPageTest() {
        app->functions()->skip();
        app->setHealth(&health);
    }
    ~MobeatzBodySyncPageTest() { app.reset(); }
    void answer(double weight, qint64 time) {
        emit health.bodyRead(
            {{"weight", QJsonObject{{"canWrite", true},
                                    {"entries", QJsonArray{QJsonObject{{"value", weight}, {"time", double(time)}, {"own", false}}}}}}});
    }
    static qint64 yesterday() { return QDateTime::currentMSecsSinceEpoch() - day; }
};

TEST_F(MobeatzBodySyncPageTest, ANewWeightFromOutsideSettlesTheReminder) {
    enterWeight("82", 31);
    Shell shell(*app, QSize(427, 952));
    open(shell);
    EXPECT_FALSE(shows(shell, "weightReminder")) << "first it looks into Health Connect";
    answer(80, yesterday());
    EXPECT_EQ("80", app->body()->weight());
    QTest::qWait(50);
    EXPECT_FALSE(shows(shell, "weightReminder"));
    QTest::qWait(2200);
    EXPECT_FALSE(shows(shell, "weightReminder"));
}

TEST_F(MobeatzBodySyncPageTest, WithoutANewWeightItAsksAfterTheAnswer) {
    enterWeight("82", 40);
    Shell shell(*app, QSize(427, 952));
    open(shell);
    answer(81, yesterday() - 50 * day);
    EXPECT_TRUE(shows(shell, "weightReminder"));
}

TEST_F(MobeatzBodySyncPageTest, WithoutAnAnswerItAsksAnywayAndALateOneSettlesIt) {
    enterWeight("82", 31);
    Shell shell(*app, QSize(427, 952));
    open(shell);
    ASSERT_TRUE(QTest::qWaitFor([&] { return shows(shell, "weightReminder"); }, 3000));
    answer(80, yesterday());
    EXPECT_TRUE(gone(shell, "weightReminder"));
}

TEST_F(MobeatzBodySyncPageTest, LooksAgainWhenTheAppComesBack) {
    enterWeight("82", 1);
    Shell shell(*app, QSize(427, 952));
    open(shell);
    answer(82, yesterday());
    const int reads = health.bodyReads;
    comeBack();
    EXPECT_EQ(reads + 1, health.bodyReads);
}

TEST_F(MobeatzBodySyncPageTest, NothingChangesDuringATraining) {
    enterWeight("82", 1);
    Shell shell(*app, QSize(952, 427));
    open(shell);
    app->startSimulation();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->live()->seconds() >= 1; }, 5000));
    answer(80, yesterday() + day / 2);
    EXPECT_EQ("82", app->body()->weight());
    manager.device()->setPaused(true);
    ASSERT_TRUE(QTest::qWaitFor([&] { return !app->live()->running(); }, 2000));
    const int reads = health.bodyReads;
    comeBack();
    EXPECT_EQ(reads, health.bodyReads) << "a pause is still the training";
    shell.click("stopButton");
    EXPECT_EQ(reads + 1, health.bodyReads);
    answer(80, yesterday() + day / 2);
    EXPECT_EQ("80", app->body()->weight());
}

// By the page of QZ, by the trainer or at the end of a program: homeform stores the training and pauses then
TEST_F(MobeatzBodySyncPageTest, ATrainingThatEndsWithoutTheButtonOfMobeatzIsOverToo) {
    app->setTrainings(&store);
    enterWeight("82", 1);
    Shell shell(*app, QSize(952, 427));
    open(shell);
    app->startSimulation();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->live()->seconds() >= 1; }, 5000));
    const int reads = health.bodyReads;
    comeBack();
    ASSERT_EQ(reads, health.bodyReads);
    storeTraining(store, QDateTime::currentDateTime());
    manager.device()->setPaused(true);
    ASSERT_TRUE(QTest::qWaitFor([&] { return !app->live()->running(); }, 2000));
    QTest::qWait(50);
    EXPECT_TRUE(shows(shell, "summaryPage"));
    EXPECT_EQ("Training beendet", shell.text("cardTitle"));
    EXPECT_EQ(reads + 1, health.bodyReads);

    // The next one begins as always
    dynamic_cast<fakeelliptical *>(manager.device())->clearStats();
    manager.device()->setPaused(false);
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->live()->running() && app->live()->seconds() >= 1; }, 5000));
    EXPECT_FALSE(shell["summaryPage"]);
    manager.device()->setPaused(true);
    ASSERT_TRUE(QTest::qWaitFor([&] { return !app->live()->running(); }, 2000));
    EXPECT_EQ("Pause", shell.text("cardTitle"));
}

TEST_F(MobeatzBodySyncPageTest, ATrainingThatIsStoredAndGoesOnIsNotOver) {
    app->setTrainings(&store);
    Shell shell(*app, QSize(952, 427));
    app->startSimulation();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->live()->seconds() >= 1; }, 5000));
    storeTraining(store, QDateTime::currentDateTime()); // the page of QZ can do that at any time
    dynamic_cast<fakeelliptical *>(manager.device())->advance(60);
    const int seconds = app->live()->seconds();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->live()->seconds() >= seconds + 60; }, 2000));
    manager.device()->setPaused(true);
    ASSERT_TRUE(QTest::qWaitFor([&] { return !app->live()->running(); }, 2000));
    EXPECT_EQ("Pause", shell.text("cardTitle"));
}

TEST_F(MobeatzBodySyncPageTest, WhatIsBeingTypedStays) {
    enterWeight("82", 1);
    Shell shell(*app, QSize(427, 952));
    open(shell);
    answer(82, yesterday());
    shell.click("menuButton");
    shell.click("menu_zones");
    shell.type("weightField", "83");
    comeBack();
    answer(80, yesterday() + day / 2);
    EXPECT_EQ("83", shell.text("weightField"));
    const int reads = health.bodyReads;
    shell.click("doneButton");
    EXPECT_TRUE(gone(shell, "heartZonesPage"));
    EXPECT_EQ("83", app->body()->weight());
    EXPECT_EQ(reads + 1, health.bodyReads);
    answer(80, yesterday() + day / 2);
    ASSERT_EQ(1, health.bodyEntries.size());
    EXPECT_EQ(83, health.bodyEntries[0]["value"].toInt());

    shell.item->setVisible(false); // a page of QZ has its own copy
    comeBack();
    answer(79, QDateTime::currentMSecsSinceEpoch());
    EXPECT_EQ("83", app->body()->weight());
}

TEST_F(MobeatzBodyPageTest, IsPictured) {
    Screenshot screenshot;
    const auto picture = [&](const char *page, const char *name, QVariantMap properties) {
        properties["app"] = QVariant::fromValue(app.data());
        EXPECT_TRUE(screenshot.save(QUrl(QStringLiteral("qrc:/mobeatz/qml/") + page), name, properties));
    };
    picture("HeartZonesPage.qml", "koerper-fehlt", {});
    picture("WizardPage.qml", "koerper-wizard", {{"step", 4}, {"firstStart", true}});
    picture("WeightReminder.qml", "koerper-erinnerung-fehlt", {});
    app->body()->save("82,5", "183", "Male");
    picture("HeartZonesPage.qml", "koerper", {});
    picture("WeightReminder.qml", "koerper-erinnerung", {});
}
