#include "Tools/testsettings.h"
#include "androidstatusbar.h"
#include "devices/bluetooth.h"
#include "driveraccess.h"
#include "filesearcher.h"
#include "finditem.h"
#include "heartzones.h"
#include "homeform.h"
#include "matrixpackets.h"
#include "mobeatzapp.h"
#include "resumestate.h"
#include "statictrainer.h"
#include "trainerdriver.h"
#include "treadmillaccess.h"
#include "trainingfiles.h"
#include "trainingstore.h"
#include "wholeapp.h"

#include <QElapsedTimer>
#include <QDir>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <gtest/gtest.h>
#include <iostream>

// The whole app as main.cpp builds it: main.qml, homeform and the start page of Mobeatz on top
static void runAlone(const char *test) { WholeApp::runAlone(QStringLiteral("MobeatzAppTest.") + test); }
using WholeApp::load;

TEST(MobeatzAppTest, TrainsWithTheButtonsOfMobeatzThroughTheHomePageOfQz) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("TrainsWithTheButtonsOfMobeatzThroughTheHomePageOfQz");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzApp"));
    settings.qsettings.clear();
    // Not the first start: the wizard would come first
    settings.qsettings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));

    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window);
    const auto item = [&](const char *name) { return findItem(window->contentItem(), QLatin1String(name)); };
    const auto click = [&](const char *name) {
        QTest::qWait(100); // the layout has settled, else the click meets the neighbour
        QQuickItem *target = item(name);
        ASSERT_TRUE(target && target->isVisible()) << name;
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          target->mapToScene(QPointF(target->width() / 2, target->height() / 2)).toPoint());
    };
    const auto picture = [&](const char *name) {
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            window->grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS")).filePath(QLatin1String(name)));
    };
    ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
    QTest::qWait(500);
    picture("app-start.png");
    click("reminderLater"); // the weight was never entered

    click("simulationButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 2; }, 10000));
    ASSERT_TRUE(item("landscapeView"));
    QTest::qWait(300);
    picture("app-training.png");

    click("pauseButton");
    EXPECT_TRUE(QTest::qWaitFor([&] { return manager.device()->isPaused(); }, 2000));
    EXPECT_TRUE(QTest::qWaitFor([&] { return item("card")->isVisible(); }, 2000));
    click("startButton");
    EXPECT_TRUE(QTest::qWaitFor([&] { return app.live()->running(); }, 2000));

    click("pauseButton");
    EXPECT_TRUE(QTest::qWaitFor([&] { return item("card")->isVisible(); }, 2000));
    click("classicButton");
    QTest::qWait(300);
    picture("app-qz.png");
    EXPECT_FALSE(item("card")->isVisible());
    click("backButton");
    EXPECT_TRUE(item("card")->isVisible());

    // The end of a training stores it
    EXPECT_EQ(0, trainings.all().size());
    click("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.all().size() == 1; }, 3000));
    EXPECT_TRUE(trainings.all().at(0).simulated);
    EXPECT_EQ(1, trainings.all().at(0).modes.size());
    EXPECT_EQ(app.live()->zoneLimits().at(1).toInt(), trainings.all().at(0).zoneLimits.at(1));

    QTest::qWait(300);
    picture("app-zusammenfassung.png");
    ASSERT_TRUE(item("summaryPage"));
    EXPECT_TRUE(item("summaryPage")->isVisible()); // no page of QZ over it
    QTest::qWait(1500);
    EXPECT_TRUE(item("summaryPage")); // the simulator goes on, but nobody has started a training
    click("continueButton");
    QTest::qWait(300);
    picture("app-angaben.png");
    ASSERT_TRUE(item("trainingForm"));
    EXPECT_TRUE(item("trainingForm")->isVisible());
    click("cancelButton");

    // One that ends because the trainer goes: end of the simulation, the same way as another trainer
    click("startButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return item("answer2") != nullptr; }, 2000));
    picture("app-fortsetzen.png");
    click("answer2"); // not the one before
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running() && app.live()->seconds() >= 2; }, 10000));
    EXPECT_FALSE(item("summaryPage"));
    app.stopSimulation();
    ASSERT_TRUE(QTest::qWaitFor([&] { return item("summaryPage") != nullptr; }, 3000));
    EXPECT_EQ(2, trainings.all().size());
    QTest::qWait(500);
    EXPECT_TRUE(item("summaryPage"));

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

TEST(MobeatzAppTest, FirstStartShowsOnlyTheWizardOfMobeatzAndBackClosesPages) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("FirstStartShowsOnlyTheWizardOfMobeatzAndBackClosesPages");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppStart"));
    settings.qsettings.clear();
    // QZ would ask for the new Peloton login
    settings.qsettings.setValue(QZSettings::peloton_password, QStringLiteral("secret"));
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();
    homeform::loadAppTranslation(QStringLiteral("de"));

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Android")); // with the back button

    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window);
    const auto item = [&](const QString &name) { return findItem(window->contentItem(), name); };
    const auto shown = [&](const QString &name) { return item(name) && item(name)->isVisible(); };
    const auto click = [&](const QString &name) {
        QTest::qWait(100);
        ASSERT_TRUE(shown(name)) << name.toStdString();
        QQuickItem *target = item(name);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          target->mapToScene(QPointF(target->width() / 2, target->height() / 2)).toPoint());
    };
    const auto evaluate = [&](const char *expression) {
        return QQmlExpression(qmlContext(window), window, QLatin1String(expression)).evaluate();
    };
    const auto picture = [&](const char *name) {
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            window->grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS")).filePath(QLatin1String(name)));
    };
    ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
    QTest::qWait(2000); // QZ opens its wizard after 0.2 s, its question about Peloton after 1 s
    picture("app-erster-start.png");
    EXPECT_EQ(1, evaluate("stackView.depth").toInt());
    EXPECT_FALSE(evaluate("popupPelotonAuth.visible").toBool());
    EXPECT_FALSE(evaluate("rootItem.modernOfferRequested").toBool());
    ASSERT_TRUE(shown("wizardPage"));

    // On Android the header of QZ is as tall as the status bar. Mobeatz reaches the top of the window all the same,
    // its pages keep clear of the status bar themselves
    evaluate("headerToolbar.implicitHeight = 40");
    QTest::qWait(100);
    EXPECT_EQ(40, evaluate("headerToolbar.height").toInt());
    EXPECT_EQ(0, evaluate("mobeatzShell.mapToItem(null, 0, 0).y").toInt());
    EXPECT_EQ(window->height(), evaluate("mobeatzShell.height").toInt());
    evaluate("headerToolbar.implicitHeight = 0");

    window->close(); // what the back button does
    EXPECT_TRUE(window->isVisible());
    EXPECT_TRUE(QTest::qWaitFor([&] { return !item("wizardPage"); }, 1000));
    EXPECT_FALSE(evaluate("backToExitTimer.running").toBool());

    click("menuButton");
    click("menu_settings");
    click("section_General Options");
    click("setting_weight");
    ASSERT_TRUE(QTest::qWaitFor([&] { return evaluate("stackView.depth").toInt() == 2; }, 3000));
    QTest::qWait(3000);
    picture("app-einstellung.png");
    EXPECT_FALSE(shown("mobeatzSettingsPage"));
    // The page of QZ leaves out what is off
    QStringList titles;
    std::function<void(QQuickItem *)> collect = [&](QQuickItem *parent) {
        for (QQuickItem *child : parent->childItems()) {
            if (child->isVisible() && child->property("accordionContent").isValid())
                titles << child->property("title").toString();
            collect(child);
        }
    };
    collect(window->contentItem());
    const auto title = [](const char *name) { return QCoreApplication::translate("settings", name); };
    EXPECT_TRUE(titles.contains(title("General Options"))) << titles.join(", ").toStdString();
    EXPECT_FALSE(titles.contains(title("Bike Options")));
    EXPECT_FALSE(titles.contains(title("Treadmill Options")));
    EXPECT_TRUE(titles.filter("Peloton").isEmpty());

    window->close();
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown("mobeatzSettingsPage"); }, 3000));
    window->close();
    EXPECT_TRUE(QTest::qWaitFor([&] { return !item("mobeatzSettingsPage"); }, 1000));

    // The stored trainings are a layer of their own over the start page
    const QString id = storeTraining(trainings, QDateTime::currentDateTime().addDays(-1));
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown("summaryPage"); }, 1000));
    window->close();
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown("trainingForm"); }, 1000));
    window->close();
    EXPECT_TRUE(QTest::qWaitFor([&] { return !shown("trainingForm"); }, 1000));
    click("menuButton");
    click("menu_history");
    click("training-" + id);
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown("trainingPage"); }, 1000));
    QMetaObject::invokeMethod(item("deleteButton"), "clicked"); // below the edge of this small window
    for (const char *page : {"question", "trainingPage", "trainingsPage"}) {
        ASSERT_TRUE(QTest::qWaitFor([&] { return shown(page); }, 1000)) << page;
        window->close();
        EXPECT_TRUE(QTest::qWaitFor([&] { return !shown(page); }, 1000)) << page;
    }
    EXPECT_EQ(1, trainings.all().size());
    EXPECT_FALSE(evaluate("backToExitTimer.running").toBool());

    // QZ keeps a copy of these two in main.qml and writes it back
    app.functions()->switchOn("peloton");
    evaluate("pelotonLoginSettings.peloton_username = 'me@example.org'");
    QTest::qWait(1000);
    EXPECT_EQ(QStringLiteral("secret"), QSettings().value(QZSettings::peloton_password).toString());

    window->close(); // nothing left to close: QZ asks to press again
    EXPECT_TRUE(window->isVisible());
    EXPECT_TRUE(evaluate("backToExitTimer.running").toBool());

    // Pages over a view too, also as the second press
    app.startSimulation();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running() && shown("moreButton"); }, 10000));
    evaluate("backToExitTimer.restart()");
    click("moreButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown("evaluationButton"); }, 1000));
    click("evaluationButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown("evaluationPage"); }, 1000));
    window->close();
    EXPECT_TRUE(window->isVisible());
    EXPECT_TRUE(QTest::qWaitFor([&] { return !shown("evaluationPage"); }, 1000));

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

TEST(MobeatzAppTest, APlanSetsTheResistanceAndIsStoredWithTheTraining) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("APlanSetsTheResistanceAndIsStoredWithTheTraining");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppPlan"));
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));
    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
    QTest::qWait(500);
    const auto press = [&](const char *name) {
        QQuickItem *button = findItem(window->contentItem(), QLatin1String(name));
        ASSERT_TRUE(button) << name;
        QMetaObject::invokeMethod(button, "clicked");
    };
    const auto levelBecomes = [&](int level) {
        return QTest::qWaitFor([&] { return manager.device() && qRound(manager.device()->currentResistance().value()) == level; }, 10000);
    };

    // The simulation starts by itself, so the plan is chosen first
    ASSERT_TRUE(app.loadPlan(QStringLiteral("intervall-5x2")));
    app.resistance()->allow(ResistanceControl::Plan);
    press("simulationButton");
    EXPECT_TRUE(levelBecomes(6));
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->plan()->started(); }, 10000));
    app.live()->plan()->skip();
    EXPECT_TRUE(levelBecomes(14));
    EXPECT_EQ(1, app.live()->plan()->index());
    EXPECT_EQ(ResistanceControl::Plan, app.resistance()->owner());
    QTest::qWait(1500); // QZ notes a line per second

    press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.all().size() == 1; }, 3000));
    EXPECT_EQ(QStringLiteral("intervall-5x2"), trainings.all().at(0).plan);
    EXPECT_TRUE(QTest::qWaitFor([&] { return app.resistance()->owner() == ResistanceControl::Nobody; }, 1000));

    // The program QZ writes of every training has the levels too, not only the time
    const QStringList programs = QDir(folder.filePath(QStringLiteral("workout"))).entryList({QStringLiteral("*_session.xml")});
    ASSERT_EQ(1, programs.size());
    QSet<int> levels;
    for (const trainrow &row : trainprogram::loadXML(folder.filePath("workout/" + programs.at(0)), ELLIPTICAL))
        levels.insert(row.resistance);
    EXPECT_TRUE(levels.contains(6));
    EXPECT_TRUE(levels.contains(14));

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

TEST(MobeatzAppTest, ANewTrainingEndsThePulserholungAndIsStoredWhole) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("ANewTrainingEndsThePulserholungAndIsStoredWhole");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppRecovery"));
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
    settings.qsettings.setValue(HeartZones::maximumKey, 130); // the pulse of the simulator begins in zone 2
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));
    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
    QTest::qWait(500);
    const auto item = [&](const char *name) { return findItem(window->contentItem(), QLatin1String(name)); };
    const auto press = [&](const char *name) {
        ASSERT_TRUE(item(name)) << name;
        QMetaObject::invokeMethod(item(name), "clicked");
    };
    press("simulationButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 5; }, 15000));
    press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return item("recoveryPanel") && item("recoveryPanel")->isVisible(); }, 3000));
    ASSERT_EQ(1, trainings.all().size());
    const TrainingInfo first = trainings.all().at(0);

    // The pulse goes on, the training does not
    const int seconds = app.live()->seconds(), left = app.recovery()->secondsLeft(), pulse = app.recovery()->pulse();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.recovery()->pulse() < pulse && app.recovery()->secondsLeft() < left; }, 6000));
    EXPECT_EQ("measuring", app.recovery()->state().toStdString());
    EXPECT_EQ(seconds, app.live()->seconds());

    // As the button at the trainer does it, below the page
    ASSERT_TRUE(QMetaObject::invokeMethod(homeform::singleton(), "StartFromDevice"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.recovery()->state().isEmpty(); }, 1000));
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running() && app.live()->seconds() >= 6; }, 15000));
    EXPECT_FALSE(item("summaryPage"));
    press("pauseButton"); // from here on it counts, but nobody sees it
    ASSERT_TRUE(QTest::qWaitFor([&] { return !app.live()->running(); }, 2000));
    const int trained = app.live()->seconds();
    QTest::qWait(3000);
    EXPECT_EQ("", app.recovery()->state().toStdString());
    press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.all().size() == 2; }, 3000));
    EXPECT_LE(app.recovery()->secondsLeft(), 58); // looks five times a second
    EXPECT_GT(app.recovery()->secondsLeft(), 45);
    const Training second = trainings.load(trainings.all().at(0).id);
    EXPECT_NE(first.id, second.info.id);
    EXPECT_NEAR(trained, second.info.seconds, 2); // homeform makes up for late ticks with the next one, not at the end
    EXPECT_GT(second.heart.value(0), 0);
    EXPECT_EQ(first.seconds, trainings.info(first.id).seconds);
    EXPECT_TRUE(std::isnan(trainings.info(first.id).heartRecovery));

    // With the simulator goes what the pulse comes from
    EXPECT_EQ("measuring", app.recovery()->state().toStdString());
    ASSERT_TRUE(QTest::qWaitFor([&] { return item("summaryPage") != nullptr; }, 1000));
    press("continueButton");
    QTest::qWait(100);
    press("cancelButton");
    press("startButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return item("answer2") != nullptr; }, 2000));
    press("answer2"); // not the one before
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running() && app.live()->seconds() >= 5; }, 15000));
    app.stopSimulation();
    EXPECT_EQ(3, trainings.all().size());
    EXPECT_EQ("", app.recovery()->state().toStdString());

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

// It ends nothing: the training goes on, is stored as a whole and like one without it
TEST(MobeatzAppTest, ATrainingWithATargetTimeGoesOnAfterItAndIsStored) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("ATrainingWithATargetTimeGoesOnAfterItAndIsStored");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppTargetTime"));
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
    settings.qsettings.setValue(QStringLiteral("mobeatz/simulation_speed"), 20);
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));
    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
    QTest::qWait(500);
    const auto press = [&](const char *name) {
        QQuickItem *button = findItem(window->contentItem(), QLatin1String(name));
        ASSERT_TRUE(button) << name;
        QMetaObject::invokeMethod(button, "clicked");
    };

    TargetTime *target = app.live()->targetTime();
    int reached = 0;
    QObject::connect(target, &TargetTime::reached, [&] { reached++; });
    press("simulationButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() > 0; }, 10000));
    ASSERT_TRUE(target->choose(2));
    // QZ notes a line per second of the real time and can be 2 s behind: it makes up for late ticks only when they are a
    // second late (homeform::update()). So the training goes on for longer than that, measured by the same clock
    QElapsedTimer clock;
    clock.start();
    ASSERT_TRUE(QTest::qWaitFor([&] { return reached > 0; }, 30000));
    const qint64 untilTarget = clock.elapsed();
    ASSERT_TRUE(QTest::qWaitFor([&] { return clock.elapsed() >= untilTarget + 5000 && app.live()->seconds() >= 180; }, 30000));
    EXPECT_EQ(1, reached);
    EXPECT_TRUE(app.live()->running());
    EXPECT_FALSE(app.programLoaded());

    press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.all().size() == 1; }, 3000));
    EXPECT_GT(trainings.all().at(0).seconds, untilTarget / 1000 + 1) << "stored with what came after the target";
    EXPECT_EQ(QString(), trainings.all().at(0).plan);
    EXPECT_EQ(0, target->minutes()) << "the next training has none";

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

TEST(MobeatzAppTest, AnOldTrainingIsTrainedAgainWithItsLevels) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("AnOldTrainingIsTrainedAgainWithItsLevels");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppReplay"));
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));
    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
    QTest::qWait(500);
    const auto press = [&](const char *name) {
        QQuickItem *button = findItem(window->contentItem(), QLatin1String(name));
        ASSERT_TRUE(button) << name;
        QMetaObject::invokeMethod(button, "clicked");
    };
    const auto levelBecomes = [&](int level) {
        return QTest::qWaitFor([&] { return manager.device() && qRound(manager.device()->currentResistance().value()) == level; }, 10000);
    };

    const QString old = storeTraining(trainings, QDateTime::currentDateTime().addDays(-1), 60, [](int second) {
        return TrainingSecond{100, 120, 62, second < 20 ? 9. : 12.};
    });
    ASSERT_TRUE(app.replay()->start(old, true));
    press("simulationButton");
    EXPECT_TRUE(levelBecomes(9));
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 16; }, 25000));
    EXPECT_EQ(9, qRound(manager.device()->currentResistance().value()));
    EXPECT_EQ(QStringLiteral("Stufe 12"), app.live()->plan()->nextTarget());
    EXPECT_TRUE(app.live()->metric(QStringLiteral("templateGap"))->available());
    EXPECT_TRUE(levelBecomes(12));
    // The program of QZ starts and counts by its own clock, 1 to 3 seconds behind the training
    EXPECT_NEAR(20, app.live()->seconds(), 4);
    QTest::qWait(1500);

    press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.all().size() == 2; }, 3000));
    EXPECT_EQ(old, trainings.all().at(0).templateId);
    EXPECT_EQ("nachfahren-" + old, trainings.all().at(0).plan);
    EXPECT_TRUE(QTest::qWaitFor([&] { return !app.live()->plan()->active(); }, 1000));
    EXPECT_FALSE(app.live()->templateTraining()->active());
    EXPECT_EQ(QString(), app.replay()->id());
    EXPECT_EQ(ResistanceControl::Nobody, app.resistance()->owner());

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

TEST(MobeatzAppTest, AStoppedStandardtestShowsWhyItDoesNotCount) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("AStoppedStandardtestShowsWhyItDoesNotCount");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppStandardTest"));
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/announcements"), true);
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    struct Speaker : AnnouncementOutput {
        QStringList said;
        void play(const Announcement &announcement, const Loudness &) override { said.append(announcement.files.join('+')); }
        void stop() override { said.append("stop"); }
    };
    Speaker *speaker = new Speaker;
    app.announcements()->setOutput(speaker);
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));
    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
    QTest::qWait(500);
    const auto press = [&](const char *name) {
        QQuickItem *button = findItem(window->contentItem(), QLatin1String(name));
        ASSERT_TRUE(button) << name;
        QMetaObject::invokeMethod(button, "clicked");
    };

    ASSERT_TRUE(app.loadPlan(app.standardTests()->planId(12)));
    press("simulationButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.standardTests()->run().level == 12; }, 10000));
    app.live()->plan()->skip();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.standardTests()->run().from >= 0; }, 10000));
    QTest::qWait(1500);
    press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.all().size() == 1; }, 3000));
    EXPECT_EQ(QStringLiteral("test"), trainings.all().at(0).kind);
    EXPECT_EQ(12, app.standardTests()->lastLevel(true));
    QTest::qWait(300);
    EXPECT_EQ("stufe-7+dauer-300s stufe-12+dauer-1200s stop", speaker->said.join(' ').toStdString());
    press("continueButton"); // of the summary
    QTest::qWait(100);
    press("saveButton"); // the entries know the Trainingsart, the result is below
    EXPECT_EQ(QStringLiteral("test"), trainings.all().at(0).kind);
    QTest::qWait(300);
    QQuickItem *statement = findItem(window->contentItem(), QStringLiteral("testStatement"));
    ASSERT_TRUE(statement);
    EXPECT_EQ(QStringLiteral("Nicht gewertet"), statement->property("text").toString());

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

// The person sees in the training that the elliptical runs as a treadmill
TEST(MobeatzAppTest, AnotherDriverInTheTrainingMakesNoSecondTraining) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("AnotherDriverInTheTrainingMakesNoSecondTraining");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppDriver"));
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));
    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
    QTest::qWait(500);
    const auto press = [&](const char *name) {
        QQuickItem *button = findItem(window->contentItem(), QLatin1String(name));
        ASSERT_TRUE(button) << name;
        QMetaObject::invokeMethod(button, "clicked");
    };

    // Its name is one of a treadmill for QZ, and the person has said so
    const QBluetoothDeviceInfo matrix(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:01")), MatrixPackets::name, 0);
    TrainerDriver::choose(matrix.address(), matrix.name(), TrainerDriver::treadmill);
    manager.deviceDiscovered(matrix);
    app.devices()->chooseTrainer(matrix.address().toString());
    auto *asTreadmill = dynamic_cast<horizontreadmill *>(manager.device());
    ASSERT_TRUE(asTreadmill);
    HorizonTreadmillHeartRateTestAccess::replaceBluetooth(*asTreadmill);
    QPointer<bluetoothdevice> sending = asTreadmill;
    MatrixPackets::Second values;
    const auto send = [&] {
        if (auto *treadmill = dynamic_cast<horizontreadmill *>(sending.data()))
            HorizonTreadmillHeartRateTestAccess::feed(*treadmill, MatrixPackets::crossTrainerData(values));
        else if (auto *crossTrainer = dynamic_cast<ypooelliptical *>(sending.data()))
            TreadmillHeartRateTestAccess::feed(*crossTrainer, MatrixPackets::crossTrainerData(values));
    };
    send(); // at once: QZ pauses a treadmill that stands still
    QTimer sender;
    QObject::connect(&sender, &QTimer::timeout, send);
    sender.start(200);
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running(); }, 5000));
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 6; }, 12000));

    const int before = app.live()->seconds();
    const double power = manager.device()->wattsMetric().value(); // QZ calculates that of a treadmill
    const double distance = manager.device()->odometer(), energy = manager.device()->calories().value();
    EXPECT_GT(distance, 0);
    EXPECT_GT(energy, 0);
    QElapsedTimer gap;
    gap.start();
    app.devices()->chooseDriver(TrainerDriver::crossTrainer);
    auto *asCrossTrainer = dynamic_cast<ypooelliptical *>(manager.device());
    ASSERT_TRUE(asCrossTrainer);
    EXPECT_NEAR(distance, asCrossTrainer->odometer(), 0.001);
    EXPECT_NEAR(energy, asCrossTrainer->calories().value(), 0.01);
    QTest::qWait(4000); // until the trainer is connected again
    EXPECT_FALSE(app.live()->connected());
    EXPECT_FALSE(app.live()->paused());
    EXPECT_NEAR(before + gap.elapsed() / 1000.0, app.live()->seconds(), 1.5);
    EXPECT_NEAR(distance, asCrossTrainer->odometer(), 0.001);
    values.watt = 200;
    TreadmillHeartRateTestAccess::replaceBluetooth(*asCrossTrainer);
    sending = asCrossTrainer;
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running(); }, 3000));
    QTest::qWait(4000);
    EXPECT_GT(asCrossTrainer->odometer(), distance);
    EXPECT_EQ(11, app.live()->metric(QStringLiteral("resistance"))->value());
    const int withCrossTrainer = app.live()->seconds();
    EXPECT_NEAR(before + gap.elapsed() / 1000.0, withCrossTrainer, 1.5);

    // And back. It is silent, not standing still: QZ must not pause it, also not between connection and first packet
    app.devices()->chooseDriver(TrainerDriver::treadmill);
    asTreadmill = dynamic_cast<horizontreadmill *>(manager.device());
    ASSERT_TRUE(asTreadmill);
    QTest::qWait(2500);
    EXPECT_FALSE(manager.device()->isPaused());
    HorizonTreadmillHeartRateTestAccess::replaceBluetooth(*asTreadmill);
    QTest::qWait(1500);
    EXPECT_FALSE(manager.device()->isPaused());
    sending = asTreadmill;
    QTest::qWait(2500);
    EXPECT_TRUE(app.live()->running());
    const int seconds = app.live()->seconds();
    EXPECT_NEAR(before + gap.elapsed() / 1000.0, seconds, 1.5);
    press("pauseButton");
    press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.all().size() == 1; }, 3000));
    QTest::qWait(500);
    ASSERT_EQ(1, trainings.all().size());

    const TrainingInfo info = trainings.all().at(0);
    const Training training = trainings.load(info.id);
    EXPECT_NEAR(seconds + 1, training.info.seconds, 2);
    EXPECT_EQ(0, info.pauses.size());
    EXPECT_NEAR(power, training.power.at(2), 1); // the values from before
    // Not the last second before the change, the lines of the training may be one off
    EXPECT_NEAR(200, training.power.at(withCrossTrainer - 2), 1) << testing::PrintToString(training.power.toStdVector());
    int missing = 0;
    for (const double watt : training.power)
        missing += std::isnan(watt);
    EXPECT_NEAR(4 + 2.5 + 1.5, missing, 2); // also until the first packet

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

// Short, then so long that it becomes a pause. The person has a belt and lets the app follow a plan
TEST(MobeatzAppTest, AGapInTheTrainingWithAPlan) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("AGapInTheTrainingWithAPlan");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppGap"));
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    app.findChild<ConnectionGap *>()->longest = 8;
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));
    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
    QTest::qWait(500);
    const auto item = [&](const char *name) { return findItem(window->contentItem(), QLatin1String(name)); };
    const auto press = [&](const char *name) {
        ASSERT_TRUE(item(name)) << name;
        QMetaObject::invokeMethod(item(name), "clicked");
    };
    const auto picture = [&](const char *name) {
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            window->grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS")).filePath(QLatin1String(name)));
    };

    using Access = TreadmillHeartRateTestAccess;
    const QBluetoothDeviceInfo matrix(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:01")), QStringLiteral("MX-AS 1"), 0);
    manager.mobeatzGate.trainer = matrix.address();
    manager.deviceDiscovered(matrix);
    auto *trainer = dynamic_cast<ypooelliptical *>(manager.device());
    ASSERT_TRUE(trainer);
    Access::replaceBluetooth(*trainer);
    QTimer sender, belt;
    bool pedals = true;
    QObject::connect(&sender, &QTimer::timeout, [&] {
        if (trainer->connected() && pedals)
            Access::feed(*trainer, QByteArray::fromHex("880100" "2003" "7800" "7800" "0c00" "9600" "0000"));
    });
    sender.start(200);
    int pulse = 120;
    QObject::connect(&belt, &QTimer::timeout, [&] { trainer->heartRate(uint8_t(pulse = pulse == 120 ? 121 : 120)); });
    belt.start(500);

    TrainingPlan plan;
    plan.id = QStringLiteral("test");
    plan.name = QStringLiteral("Test");
    plan.groups = {PlanGroup{1, {PlanSection{600, PlanSection::Resistance, 12}}}};
    ASSERT_TRUE(app.loadPlan(plan));
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->connected(); }, 3000));
    app.resistance()->allow(ResistanceControl::Plan);
    if (manager.device()->isPaused())
        press("startButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 6; }, 12000));
    ASSERT_TRUE(app.live()->plan()->started());
    EXPECT_EQ(ResistanceControl::Plan, app.resistance()->owner());

    // Short: time and plan go on, the pulse too, all else is missing
    const double distance = trainer->odometer();
    Access::breakConnection(*trainer);
    const int begin = app.live()->seconds(), left = app.live()->plan()->remaining();
    QElapsedTimer gap; // a busy computer waits longer
    gap.start();
    QTest::qWait(5000);
    EXPECT_FALSE(app.live()->paused());
    EXPECT_NEAR(begin + gap.elapsed() / 1000.0, app.live()->seconds(), 1.5);
    EXPECT_NEAR(left - gap.elapsed() / 1000.0, app.live()->plan()->remaining(), 2);
    EXPECT_NEAR(120, app.live()->metric(QStringLiteral("heart"))->value(), 1);
    EXPECT_TRUE(std::isnan(app.live()->metric(QStringLiteral("power"))->value()));
    Access::restoreConnection(*trainer);
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running(); }, 3000));
    QTest::qWait(1000);
    EXPECT_NEAR(distance, trainer->odometer(), 0.008);
    EXPECT_EQ(ResistanceControl::Nobody, app.resistance()->owner());
    EXPECT_EQ(ResistanceControl::Plan, app.resistance()->interrupted());

    picture("vorgabe-weiter.png");
    press("resistanceButton");
    EXPECT_EQ(ResistanceControl::Plan, app.resistance()->owner());
    QTest::qWait(1500);
    EXPECT_NE(ResistanceControl::Idle, app.resistance()->state()) << "the level of the section went out at once";

    // Long: from its beginning it was a pause, and with the first movement the training goes on
    Access::breakConnection(*trainer);
    QElapsedTimer pause;
    pause.start();
    const int second = app.live()->seconds();
    const int remaining = app.live()->plan()->remaining();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->paused(); }, 11000));
    EXPECT_GE(pause.elapsed(), 6000); // it began with the last packet, long ago on a busy computer
    EXPECT_NEAR(second, app.live()->seconds(), 1);
    EXPECT_NEAR(remaining, app.live()->plan()->remaining(), 2);
    QTest::qWait(2000);
    EXPECT_NEAR(second, app.live()->seconds(), 1);
    pedals = false;
    Access::restoreConnection(*trainer);
    QTest::qWait(1500);
    EXPECT_TRUE(app.live()->paused());
    pedals = true;
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running(); }, 3000));
    const double paused = pause.elapsed() / 1000.0;
    QTest::qWait(4000);
    EXPECT_TRUE(app.live()->running());
    const int seconds = app.live()->seconds();
    EXPECT_NEAR(second + 4, seconds, 2);
    press("pauseButton");
    press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.all().size() == 1; }, 3000));

    const TrainingInfo info = trainings.all().at(0);
    const Training training = trainings.load(info.id);
    EXPECT_NEAR(seconds + 1, training.info.seconds, 2);
    EXPECT_EQ(150, training.info.averagePower);
    ASSERT_EQ(1, info.pauses.size());
    EXPECT_NEAR(second, info.pauses.at(0).second, 1);
    EXPECT_NEAR(paused, info.pauses.at(0).duration, 2);
    int missing = 0;
    for (int i = 0; i < training.power.size(); i++) {
        missing += std::isnan(training.power.at(i));
        EXPECT_NE(0, training.power.at(i)) << i;
        EXPECT_NE(0, training.cadence.at(i)) << i;
        EXPECT_NE(0, training.speed.at(i)) << i;
    }
    EXPECT_NEAR(5, missing, 2);
    EXPECT_TRUE(std::isnan(training.power.at(begin + 3)));
    EXPECT_NEAR(120, training.heart.at(begin + 3), 1);

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

// What homeform keeps between two trainers: pause, stop and the lines of the training
TEST(MobeatzAppTest, ASimulationAndTheTrainerAfterItAreTwoTrainings) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("ASimulationAndTheTrainerAfterItAreTwoTrainings");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppSwitch"));
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));
    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
    QTest::qWait(500);
    const auto press = [&](const char *name) {
        QQuickItem *button = findItem(window->contentItem(), QLatin1String(name));
        ASSERT_TRUE(button) << name;
        QMetaObject::invokeMethod(button, "clicked");
    };
    const auto paused = [&](bool paused) {
        return QTest::qWaitFor([&] { return manager.device() && manager.device()->isPaused() == paused; }, 3000);
    };

    // Paused and not ended: the change of the trainer ends it
    press("simulationButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 3; }, 10000));
    press("pauseButton");
    ASSERT_TRUE(paused(true));
    app.stopSimulation();
    ASSERT_EQ(1, trainings.all().size());
    EXPECT_TRUE(trainings.all().at(0).simulated);
    QTest::qWait(1200); // the names of the files have seconds

    // A Matrix without Bluetooth: the test sends its packets
    using Access = TreadmillHeartRateTestAccess;
    const QBluetoothDeviceInfo matrix(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:01")), QStringLiteral("MX-AS 1"), 0);
    manager.mobeatzGate.trainer = matrix.address();
    manager.deviceDiscovered(matrix);
    auto *trainer = dynamic_cast<ypooelliptical *>(manager.device());
    ASSERT_TRUE(trainer);
    Access::replaceBluetooth(*trainer);
    QByteArray packet = QByteArray::fromHex("880100" "0000" "0000" "0000" "0c00" "0000" "0000");
    QTimer sender;
    QObject::connect(&sender, &QTimer::timeout, [&] {
        if (trainer->connected())
            Access::feed(*trainer, packet);
    });
    sender.start(200);

    // Ended before: nothing runs until somebody presses start
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->connected(); }, 3000));
    EXPECT_TRUE(trainer->isPaused());
    EXPECT_FALSE(app.live()->running());
    press("startButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running(); }, 3000));
    QTest::qWait(3000); // stands still
    EXPECT_EQ(0, app.live()->seconds());
    packet = QByteArray::fromHex("880100" "2003" "7800" "7800" "0c00" "9600" "0000"); // 8 km/h, 60 rpm, level 12, 150 W
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 4; }, 8000));
    QElapsedTimer pause; // a busy computer makes it longer than the test waits
    pause.start();
    press("pauseButton");
    ASSERT_TRUE(paused(true));
    QTest::qWait(3000);
    press("startButton");
    ASSERT_TRUE(paused(false));
    const double pauseSeconds = pause.elapsed() / 1000.0;
    QTest::qWait(2000);
    Access::breakConnection(*trainer);
    QTest::qWait(4000);
    Access::restoreConnection(*trainer);
    QTest::qWait(3000);
    const int seconds = app.live()->seconds();
    press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.all().size() == 2; }, 3000));

    const TrainingInfo info = trainings.all().at(0);
    EXPECT_FALSE(info.simulated);
    const Training training = trainings.load(info.id);
    EXPECT_NEAR(seconds + 1, training.info.seconds, 2);
    EXPECT_GE(seconds, 12);
    EXPECT_NEAR(150, training.info.averagePower, 1);
    int missing = 0;
    for (const double watt : training.power)
        missing += std::isnan(watt);
    EXPECT_NEAR(4, missing, 1);
    EXPECT_FALSE(std::isnan(training.power.constFirst()));
    EXPECT_FALSE(std::isnan(training.power.constLast()));
    ASSERT_EQ(1, info.pauses.size());
    EXPECT_NEAR(5, info.pauses.at(0).second, 1);
    EXPECT_NEAR(pauseSeconds, info.pauses.at(0).duration, 1.5);

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

// Stopped by mistake: summary, start, Fortsetzen. In the end it is one training, and the next one is another
TEST(MobeatzAppTest, AStoppedTrainingGoesOnAsOneTraining) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("AStoppedTrainingGoesOnAsOneTraining");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppResume"));
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::bluetooth_lastdevice_name, QStringLiteral("Test"));
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    TrainingStore trainings(folder.filePath(QStringLiteral("Mobeatz")), folder.path());
    MobeatzApp app(&manager);
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));
    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
    const auto item = [&](const char *name) { return findItem(window->contentItem(), QLatin1String(name)); };
    const auto press = [&](const char *name) {
        ASSERT_TRUE(QTest::qWaitFor([&] { return item(name) != nullptr; }, 5000)) << name;
        QMetaObject::invokeMethod(item(name), "clicked");
    };
    const auto stop = [&] {
        press("pauseButton");
        ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->paused(); }, 5000));
        press("stopButton");
        press("continueButton"); // of the summary
        press("cancelButton");   // of the entries
        ASSERT_TRUE(QTest::qWaitFor([&] { return !app.resume()->offer().isEmpty(); }, 3000));
    };

    const QString shown = storeTraining(trainings, QDateTime(QDate(2026, 12, 1), QTime(18, 0)));
    press("simulationButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->connected(); }, 5000));
    TrainingPlan plan;
    plan.id = QStringLiteral("test");
    plan.name = QStringLiteral("Test");
    plan.groups = {PlanGroup{1, {PlanSection{600, PlanSection::Resistance, 12}}}};
    ASSERT_TRUE(app.loadPlan(plan));
    ASSERT_TRUE(app.chooseTemplate(shown));
    app.resistance()->allow(ResistanceControl::Plan);
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 8 && app.live()->plan()->started(); }, 20000));
    ASSERT_NO_FATAL_FAILURE(stop());
    ASSERT_EQ(2, trainings.all().size()); // with the Vorlage
    const TrainingInfo before = trainings.all().at(0);
    const Training first = trainings.load(before.id);
    const double distance = first.distance;

    press("startButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return item("resumeQuestion")->property("active").toBool(); }, 3000));
    EXPECT_FALSE(app.live()->running()) << "nothing begins before the answer";
    EXPECT_TRUE(item("questionText")->property("text").toString().contains("Simulierter Trainer"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return before.end().secsTo(QDateTime::currentDateTime()) >= 3; }, 5000)); // the pause
    press("answer1");
    EXPECT_EQ(before.seconds - 1, app.live()->seconds());
    EXPECT_EQ(before.seconds, app.live()->history().seconds());
    EXPECT_EQ(shown, app.live()->templateTraining()->id());
    EXPECT_NEAR(distance, manager.device()->currentDistance().value(), 0.002);
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running(); }, 5000)) << "the simulator pedals";
    EXPECT_TRUE(app.live()->plan()->started());
    EXPECT_NEAR(600 - before.seconds, app.live()->plan()->remaining(), 3);
    EXPECT_EQ(ResistanceControl::Nobody, app.resistance()->owner());
    EXPECT_EQ(PulseControl::Off, app.live()->pulseControl()->state());
    EXPECT_EQ(PowerControl::Off, app.live()->powerControl()->state());
    EXPECT_FALSE(item("resumeQuestion")->property("active").toBool());
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= before.seconds + 6; }, 20000));
    EXPECT_GT(manager.device()->currentDistance().value(), distance);
    ASSERT_NO_FATAL_FAILURE(stop());

    ASSERT_EQ(2, trainings.all().size()); // with the Vorlage
    const TrainingInfo after = trainings.all().at(0);
    const Training whole = trainings.load(after.id);
    EXPECT_EQ(before.id, after.id);
    EXPECT_GE(after.seconds, before.seconds + 4); // homeform makes up for late ticks with the next one, not at the end
    EXPECT_EQ("test", after.plan.toStdString());
    EXPECT_EQ(shown, after.templateId);
    EXPECT_GT(whole.distance, distance);
    for (int i = 0; i < before.seconds; i++)
        EXPECT_TRUE(first.power.at(i) == whole.power.at(i) || std::isnan(first.power.at(i))) << i;
    ASSERT_GE(after.pauses.size(), 1);
    EXPECT_EQ(before.seconds - 1, after.pauses.constLast().second);
    EXPECT_NEAR(QDateTime::currentDateTime().toSecsSinceEpoch(), after.end().toSecsSinceEpoch(), 5);

    press("startButton");
    press("answer2");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running() && app.live()->seconds() >= 3 &&
                                             app.live()->seconds() < before.seconds; }, 10000));
    EXPECT_FALSE(app.live()->plan()->active());
    EXPECT_EQ("", app.live()->templateTraining()->id().toStdString());
    ASSERT_NO_FATAL_FAILURE(stop());
    ASSERT_EQ(3, trainings.all().size()); // with the Vorlage
    EXPECT_EQ(after.seconds, trainings.info(after.id).seconds);

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}

// After a crash: stored at the start, asked before a trainer is there, and it goes on with the first movement on it
TEST(MobeatzAppTest, ATrainingThatACrashHasCutOffGoesOnWithTheTrainer) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_APP_TEST"))
        return runAlone("ATrainingThatACrashHasCutOffGoesOnWithTheTrainer");

    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzAppCrash"));
    settings.qsettings.clear();
    settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0); // no question over the page
    settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    settings.qsettings.sync();
    settings.activate();
    AndroidStatusBar::registerQmlType();
    qml_register_types_org_cagnulein_qdomyoszwift();

    QTemporaryDir folder;
    QDir::setCurrent(folder.path()); // where homeform writes on Linux
    const QString stored = folder.filePath(QStringLiteral("Mobeatz"));
    const QDateTime start = QDateTime::fromSecsSinceEpoch(QDateTime::currentSecsSinceEpoch() - 700);
    { // what is left of the run before
        TrainingStore before(stored, folder.path());
        StaticTrainer trainer(100, 120, 60, 6);
        LiveState live;
        ResumeState state;
        state.machine = ELLIPTICAL;
        state.trainer = QStringLiteral("MX-AS 1");
        state.targetMinutes = 30;
        for (int second = 0; second < 640; second++) {
            trainer.setSeconds(second);
            live.update(&trainer);
            before.track(live, QString(), trainer.evaluation.changes(), QString(),
                         start.addSecs(second).toMSecsSinceEpoch(), state.toString());
        }
        QTest::qWait(20); // the clock of the file system is some ms behind
        writeTraining(folder.filePath(QStringLiteral("0QZ-backup-test.fit")), trainingLines(start, 600));
        QTest::qWait(20);
    }

    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    FileSearcher fileSearcher;
    TrainingStore trainings(stored, folder.path());
    MobeatzApp app(&manager);
    app.devices()->problemOfPhone = [] { return QString(); };
    QQmlApplicationEngine engine;
    ASSERT_NO_FATAL_FAILURE(load(engine, manager, app, fileSearcher, trainings, "Other"));
    QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
    const auto item = [&](const char *name) { return findItem(window->contentItem(), QLatin1String(name)); };
    const auto press = [&](const char *name) {
        ASSERT_TRUE(QTest::qWaitFor([&] { return item(name) != nullptr; }, 5000)) << name;
        QMetaObject::invokeMethod(item(name), "clicked");
    };
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.resume()->asking() && item("questionText"); }, 5000));
    ASSERT_EQ(1, trainings.all().size()) << "safe before the answer: QZ writes over its backups";
    const QString id = trainings.all().at(0).id;
    EXPECT_EQ(600, trainings.info(id).seconds);
    EXPECT_TRUE(trainings.recoverable().isEmpty());
    EXPECT_TRUE(item("questionText")->property("text").toString().contains("10:00 trainiert"));
    EXPECT_FALSE(item("summaryPage"));
    press("answer1");
    EXPECT_TRUE(app.resume()->waiting());
    ASSERT_TRUE(QTest::qWaitFor([&] { return item("devicesNotice") && item("devicesNotice")->isVisible(); }, 2000));

    using Access = TreadmillHeartRateTestAccess;
    const QBluetoothDeviceInfo matrix(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:01")), QStringLiteral("MX-AS 1"), 0);
    manager.mobeatzGate.trainer = matrix.address();
    manager.deviceDiscovered(matrix);
    auto *trainer = dynamic_cast<ypooelliptical *>(manager.device());
    ASSERT_TRUE(trainer);
    Access::replaceBluetooth(*trainer);
    QByteArray packet = QByteArray::fromHex("880100" "0000" "0000" "0000" "0c00" "0000" "0000");
    QTimer sender;
    QObject::connect(&sender, &QTimer::timeout, [&] {
        if (trainer->connected())
            Access::feed(*trainer, packet);
    });
    sender.start(200);
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.resuming(); }, 5000)) << "without another question";
    EXPECT_FALSE(app.resume()->waiting());
    EXPECT_EQ(30, app.live()->targetTime()->minutes());
    QTest::qWait(1500); // stands still
    EXPECT_FALSE(app.live()->running());
    EXPECT_EQ(599, app.live()->seconds());
    packet = QByteArray::fromHex("880100" "2003" "7800" "7800" "0c00" "9600" "0000"); // 8 km/h, 60 rpm, level 12, 150 W
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running(); }, 5000));
    EXPECT_EQ(ResistanceControl::Nobody, app.resistance()->owner());
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 606; }, 20000));

    press("pauseButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->paused(); }, 5000));
    press("stopButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return trainings.info(id).seconds > 600; }, 5000));
    ASSERT_EQ(1, trainings.all().size());
    const Training whole = trainings.load(id);
    EXPECT_GE(whole.info.seconds, 606);
    EXPECT_EQ(100, whole.power.at(300));
    EXPECT_EQ(150, whole.power.at(604));
    EXPECT_GT(whole.distance, 599 * 8 / 3600.);
    ASSERT_EQ(1, whole.info.pauses.size());
    EXPECT_EQ(599, whole.info.pauses.at(0).second);
    EXPECT_GE(whole.info.pauses.at(0).duration, 100);

    std::cout.flush();
    std::_Exit(HasFailure() ? 1 : 0);
}
