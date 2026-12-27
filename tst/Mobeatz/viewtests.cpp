#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "evaluationstate.h"
#include "mobeatzapp.h"
#include "page.h"
#include "screenshot.h"
#include "simulatedbike.h"
#include "statictrainer.h"
#include "treadmillaccess.h"

#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTest>
#include <gtest/gtest.h>

class MobeatzViewTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzView")};
    LiveState live;
    MobeatzViewTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
    }
    QVariantMap properties() { return {{QStringLiteral("live"), QVariant::fromValue(&live)}}; }
    void train(fakeelliptical &device, int seconds) {
        for (int i = 0; i < seconds; i++) {
            device.advance(1);
            live.update(&device);
        }
    }
};

TEST_F(MobeatzViewTest, LandscapeShowsTheValuesOfTheLiveState) {
    fakeelliptical device(false, false, true);
    train(device, 400);
    Page page("LiveFrame.qml", properties(), landscape);
    EXPECT_EQ(QStringLiteral("6:40"), page.text("fieldTime"));
    EXPECT_EQ(live.metric(QStringLiteral("power"))->text(), page.text("fieldMain"));
    EXPECT_EQ(live.metric(QStringLiteral("heart"))->text(), page.text("sunPulse"));
    EXPECT_EQ(live.metric(QStringLiteral("cadence"))->text(), page.text("field0"));
    EXPECT_EQ(QStringLiteral("14"), page.text("field1"));
    EXPECT_EQ(live.zoneName(), page.text("zoneName"));
    EXPECT_EQ(QStringLiteral("Simuliert"), page.text("badge"));
}

TEST_F(MobeatzViewTest, SaysThatTheStorageIsFull) {
    StaticTrainer trainer(100, 120, 60, 7);
    live.update(&trainer);
    QVariantMap full = properties();
    full[QStringLiteral("storageFull")] = true;
    EXPECT_EQ(QStringLiteral("Speicher voll"), Page("LiveFrame.qml", full, portrait).text("badge"));
    trainer.online = false;
    live.update(&trainer);
    EXPECT_EQ(QStringLiteral("Keine Verbindung"), Page("LiveFrame.qml", full, portrait).text("badge"));
}

TEST_F(MobeatzViewTest, LandscapeShowsMissingValuesAsMissing) {
    StaticTrainer trainer(qQNaN(), qQNaN(), qQNaN(), 7);
    live.update(&trainer);
    Page page("LiveFrame.qml", properties(), portrait);
    EXPECT_EQ(QStringLiteral("–"), page.text("fieldMain"));
    EXPECT_EQ(QStringLiteral("–"), page.text("sunPulse"));
    EXPECT_EQ(QStringLiteral("kein Puls"), page.text("zoneName"));
    EXPECT_EQ(QStringLiteral("7"), page.text("field1"));
    EXPECT_EQ(QStringLiteral("Kein Puls"), page.text("badge"));

    trainer.online = false;
    live.update(&trainer);
    EXPECT_EQ(QStringLiteral("–"), page.text("field1"));
    EXPECT_EQ(QStringLiteral("Keine Verbindung"), page.text("badge"));
}

TEST_F(MobeatzViewTest, LandscapeKeepsItsPartsApart) {
    const QStringList names{QStringLiteral("fieldTime"), QStringLiteral("fieldMain"), QStringLiteral("field0"),
                            QStringLiteral("field1"),    QStringLiteral("field2"),    QStringLiteral("sun"),
                            QStringLiteral("controls")};
    // power, heart, cadence, resistance with one to three digits, the heart from the lowest to the highest place
    for (const QVector<double> &v : {QVector<double>{5, 5, 5, 5}, {45, 95, 45, 45}, {999, 230, 188, 100}}) {
        for (const QSize &size : {landscape, portrait}) {
            LiveState state;
            StaticTrainer trainer(v.at(0), v.at(1), v.at(2), v.at(3));
            trainer.setProperty(LiveState::simulatedProperty, true);
            trainer.setSeconds(35999); // 9:59:59
            state.update(&trainer);
            EvaluationState evaluation;
            Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(&state)},
                                        {QStringLiteral("evaluation"), QVariant::fromValue(&evaluation)}}, size);
            QTest::qWait(50);
            const QRectF all(QPointF(0, 0), size);
            QVector<QRectF> boxes;
            for (const QString &name : names) {
                QQuickItem *item = findItem(page.item.data(), name);
                ASSERT_TRUE(item) << qPrintable(name);
                const QRectF box = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
                EXPECT_TRUE(all.contains(box)) << qPrintable(name) << " of " << size.width();
                for (int i = 0; i < boxes.size(); i++)
                    EXPECT_FALSE(boxes.at(i).intersects(box))
                        << qPrintable(name) << " over " << qPrintable(names.at(i)) << ", power " << v.at(0)
                        << ", width " << size.width();
                boxes.append(box);
                if (QQuickItem *number = findItem(item, QStringLiteral("number")))
                    EXPECT_LE(number->property("contentWidth").toReal(), item->width()) << qPrintable(name);
            }
        }
    }
}

// ---- Comparison with the trainer

class MobeatzEvaluationPageTest : public MobeatzViewTest {
  protected:
    EvaluationState evaluation;
    QVariantMap properties() {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)},
                {QStringLiteral("evaluation"), QVariant::fromValue(&evaluation)}};
    }
    // Cross Trainer Data, made up: 8 km/h, 110 steps per minute, resistance 12, 148 W
    void feed(horizontreadmill &device) {
        HorizonTreadmillHeartRateTestAccess::feed(
            device, QByteArray::fromHex("88 01 00 20 03 6e 00 6e 00 0c 00 94 00 00 00"));
        QMetaObject::invokeMethod(&device, "update", Qt::DirectConnection);
        live.update(&device);
        evaluation.update(&device);
    }
};

TEST_F(MobeatzEvaluationPageTest, ShowsWhatIsSentNextToWhatIsShownAndSwitchesTheMode) {
    settings.qsettings.setValue(QZSettings::weight, 75);
    horizontreadmill device(false, false);
    device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("11:22:33:44:55:66")), QStringLiteral("Trainer"), 0);
    device.rawRecorder.setReplaying(); // counts as connected
    device.evaluation.enable();
    feed(device);
    feed(device);
    for (const QSize &size : {landscape, portrait}) {
        evaluation.setMode(QStringLiteral("automatik"));
        feed(device);
        Page page("LiveFrame.qml", properties(), size);
        page.clickMore("evaluationButton"); // the first and only tap
        ASSERT_TRUE(page["evaluationPage"]);
        QTest::qWait(50);
        EXPECT_EQ(QStringLiteral("148"), page.text("raw_power"));
        EXPECT_EQ(QStringLiteral("157"), page.text("shown_power"));
        EXPECT_EQ(QStringLiteral("berechnet aus Gewicht und Tempo"), page.text("source_power"));
        EXPECT_EQ(QStringLiteral("110"), page.text("raw_cadence"));
        EXPECT_EQ(QStringLiteral("110"), page.text("shown_cadence"));
        EXPECT_EQ(QStringLiteral("12"), page.text("raw_resistance"));
        EXPECT_EQ(QStringLiteral("12"), page.text("shown_resistance"));
        EXPECT_EQ(QStringLiteral("Treiber: Laufband (horizontreadmill)"), page.text("driver"));
        EXPECT_TRUE(page["mode_automatik"]->property("chosen").toBool());

        page.click("mode_beides-halbiert");
        EXPECT_EQ(Evaluation::BothHalved, device.evaluation.mode());
        EXPECT_TRUE(page["mode_beides-halbiert"]->property("chosen").toBool());
        feed(device);
        EXPECT_EQ(QStringLiteral("148"), page.text("raw_power"));
        EXPECT_EQ(QStringLiteral("74"), page.text("shown_power"));
        EXPECT_EQ(QStringLiteral("vom Trainer, halbiert"), page.text("source_power"));
        EXPECT_EQ(QStringLiteral("55"), page.text("shown_cadence"));

        page.click("closeEvaluation");
        EXPECT_FALSE(page["evaluationPage"]);
    }
}

TEST_F(MobeatzEvaluationPageTest, WarnsOfOldGainsUnlessTheyAreBypassed) {
    horizontreadmill device(false, false);
    device.rawRecorder.setReplaying();
    device.evaluation.enable();
    feed(device);
    Page page("LiveFrame.qml", properties(), portrait);
    EXPECT_EQ(QStringLiteral("Kein Puls"), page.text("badge"));
    page.clickMore("evaluationButton");
    EXPECT_FALSE(page["gainsWarning"]->isVisible());

    settings.qsettings.setValue(QZSettings::watt_gain, 0.5);
    settings.qsettings.setValue(QZSettings::cadence_offset, -3);
    settings.qsettings.sync();
    feed(device);
    EXPECT_EQ(QStringList({QStringLiteral("Watt × 0,5"), QStringLiteral("UPM − 3")}), evaluation.gains());
    EXPECT_TRUE(page["gainsWarning"]->isVisible());
    EXPECT_EQ(QStringLiteral("QZ-Faktoren aktiv"), page.text("badge"));
    EXPECT_TRUE(page["badge"]->isVisible());

    evaluation.setMode(QStringLiteral("rohwerte"));
    EXPECT_FALSE(page["gainsWarning"]->isVisible());
    EXPECT_EQ(QStringLiteral("Kein Puls"), page.text("badge"));
}

TEST_F(MobeatzEvaluationPageTest, OffersNoModesForADriverWithoutThem) {
    StaticTrainer trainer(100, 120, 60, 5);
    live.update(&trainer);
    evaluation.update(&trainer);
    Page page("LiveFrame.qml", properties(), landscape);
    page.clickMore("evaluationButton");
    ASSERT_TRUE(page["evaluationPage"]);
    EXPECT_FALSE(page["mode_rohwerte"]->isVisible());
    evaluation.setMode(QStringLiteral("rohwerte"));
    EXPECT_EQ(Evaluation::Automatic, trainer.evaluation.mode());
    evaluation.update(nullptr); // the connection was given up
    EXPECT_EQ(QString(), evaluation.driver());
}

TEST_F(MobeatzEvaluationPageTest, ScreenshotsOfTheComparison) {
    settings.qsettings.setValue(QZSettings::weight, 75);
    horizontreadmill device(false, false);
    device.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("11:22:33:44:55:66")), QStringLiteral("Trainer"), 0);
    device.rawRecorder.setReplaying();
    device.evaluation.enable();
    feed(device);
    feed(device);
    const QUrl url(QStringLiteral("qrc:/mobeatz/qml/EvaluationPage.qml"));
    EXPECT_TRUE(Screenshot().save(url, QStringLiteral("werte-automatik"), properties()));
    settings.qsettings.setValue(QZSettings::watt_gain, 0.5);
    settings.qsettings.sync();
    evaluation.setMode(QStringLiteral("beides-halbiert"));
    feed(device);
    EXPECT_TRUE(Screenshot().save(url, QStringLiteral("werte-halbiert-mit-faktor"), properties()));
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")), QStringLiteral("landschaft-faktor-warnung"), properties()));
}

TEST_F(MobeatzViewTest, TimeWindowGoesThroughItsChoicesAndIsRemembered) {
    {
        Page page("LiveFrame.qml", properties(), landscape);
        EXPECT_EQ(300, page["landscapeView"]->property("timeWindow").toInt());
        for (const auto &[choice, text, seconds] : {std::make_tuple("timeWindow60", "1 min", 60), {"timeWindow300", "5 min", 300},
                                                    {"timeWindow0", "Alles", 0}, {"timeWindow900", "15 min", 900}}) {
            page.clickMore(choice);
            EXPECT_EQ(seconds, page["landscapeView"]->property("timeWindow").toInt());
            page.click("moreButton");
            QTest::qWait(50);
            EXPECT_EQ(QLatin1String(text), page.text(choice));
            EXPECT_TRUE(page[choice]->property("selected").toBool()) << text;
            page.click(choice);
        }
    }
    Page again("LiveFrame.qml", properties(), landscape);
    EXPECT_EQ(900, again["landscapeView"]->property("timeWindow").toInt());
}

TEST_F(MobeatzViewTest, StartsWithTheLastView) {
    QVariantMap two = properties();
    const auto view = [](const char *id) {
        return QVariantMap{{QStringLiteral("id"), QLatin1String(id)},
                           {QStringLiteral("name"), QLatin1String(id)},
                           {QStringLiteral("source"), QStringLiteral("LandscapeView.qml")}};
    };
    two.insert(QStringLiteral("views"), QVariantList{view("landscape"), view("other")});
    {
        Page page("LiveFrame.qml", two, landscape);
        EXPECT_EQ(QStringLiteral("landscape"), page.item->property("currentView").toString());
        // Wipe to the left
        QTest::mousePress(&page.window, Qt::LeftButton, Qt::NoModifier, QPoint(700, 200));
        for (int x = 680; x >= 100; x -= 20) {
            QTest::mouseMove(&page.window, QPoint(x, 200));
            QTest::qWait(8);
        }
        QTest::mouseRelease(&page.window, Qt::LeftButton, Qt::NoModifier, QPoint(100, 200));
        EXPECT_TRUE(QTest::qWaitFor([&] { return page.item->property("currentView") == QStringLiteral("other"); }, 3000));
        QTest::qWait(600);
    }
    Page again("LiveFrame.qml", two, landscape);
    EXPECT_EQ(QStringLiteral("other"), again.item->property("currentView").toString());
    EXPECT_TRUE(again["landscapeView"]);
}

TEST_F(MobeatzViewTest, FallsBackToTheFirstViewWhenTheLastOneIsUnknown) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("gone"));
    settings.qsettings.sync();
    Page page("LiveFrame.qml", properties(), landscape);
    EXPECT_EQ(QStringLiteral("landscape"), page.item->property("currentView").toString());
    EXPECT_TRUE(page["landscapeView"]);
}

TEST_F(MobeatzViewTest, GlidesAndBeatsUnlessMotionIsReduced) {
    for (const bool reduced : {false, true}) {
        LiveState state;
        fakeelliptical device(false, false, true);
        for (int i = 0; i < 300; i++) {
            device.advance(1);
            state.update(&device);
        }
        Page page("LiveFrame.qml",
                  {{QStringLiteral("live"), QVariant::fromValue(&state)}, {QStringLiteral("reducedMotion"), reduced}},
                  landscape);
        QTest::qWait(1000);
        device.advance(1);
        state.update(&device);
        double beat = 0;
        bool between = false;
        for (int i = 0; i < 60; i++) {
            QTest::qWait(15);
            beat = qMax(beat, page["heartBeat"]->property("beat").toDouble());
            const double shown = page["landscapeView"]->property("shownSeconds").toDouble();
            between = between || (shown > 300.05 && shown < 300.95);
        }
        EXPECT_EQ(!reduced, beat > 0.5);
        EXPECT_EQ(!reduced, between);
        EXPECT_TRUE(QTest::qWaitFor([&] { return page["landscapeView"]->property("shownSeconds").toDouble() == state.seconds(); }, 2000));
    }
}

// Once a second the curves are drawn anew, in between only the finished picture moves. Both must not become slower
// with the length of the training. The numbers are for this computer without a GPU, not for the phone
TEST_F(MobeatzViewTest, StaysAsFastAfterTwoHoursAsAtTheStart) {
    double drawing[2] = {}, frames[2] = {};
    const int lengths[2] = {600, 7200};
    settings.qsettings.setValue(QStringLiteral("mobeatz/time_window"), 0);
    settings.qsettings.sync();
    for (int run = 0; run < 2; run++) {
        LiveState state;
        fakeelliptical device(false, false, true);
        for (int i = 0; i < lengths[run]; i++) {
            device.advance(1);
            state.update(&device);
        }
        Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(&state)}}, landscape);
        QTest::qWait(500);

        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < 50; i++)
            QMetaObject::invokeMethod(page["landscapeView"], "draw");
        drawing[run] = clock.nsecsElapsed() / 50 / 1e6;

        // 5 seconds of training with beating heart and a new value every second
        QSignalSpy swapped(&page.window, &QQuickWindow::frameSwapped);
        clock.start();
        for (int i = 0; i < 5; i++) {
            device.advance(1);
            state.update(&device);
            QTest::qWait(1000);
        }
        frames[run] = swapped.count() * 1000.0 / clock.elapsed();
    }
    std::cout << "Landscape, curves prepared after 10 min: " << drawing[0] << " ms, after 2 h: " << drawing[1]
              << " ms; frames per second " << frames[0] << " and " << frames[1] << std::endl;
    EXPECT_LT(drawing[1], 5 * drawing[0] + 5);
    EXPECT_LT(drawing[1], 200); // of 1000 until the next value
    EXPECT_GT(frames[1], 0.6 * frames[0]);
}

// ---- Start page

class MobeatzShellTest : public MobeatzViewTest {
  protected:
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    MobeatzShellTest() { manager.homeformLoaded = true; }
};

TEST_F(MobeatzShellTest, StartsASimulatedTrainingAndGoesBackToTheSearch) {
    MobeatzApp app(&manager);
    Page page("MobeatzShell.qml", {{QStringLiteral("app"), QVariant::fromValue(&app)}}, portrait);
    EXPECT_EQ(QStringLiteral("Trainer wählen"), page.text("pageTitle"));
    EXPECT_FALSE(page["landscapeView"]);

    page.click("simulationButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 2; }, 5000));
    EXPECT_TRUE(app.live()->simulated());
    EXPECT_TRUE(page["landscapeView"]);
    EXPECT_FALSE(page["card"]->isVisible());

    QSignalSpy startPause(page.item.data(), SIGNAL(startPauseRequested())), stop(page.item.data(), SIGNAL(stopRequested()));
    page.click("pauseButton");
    EXPECT_EQ(1, startPause.count());
    manager.device()->setPaused(true); // what homeform does then
    EXPECT_TRUE(QTest::qWaitFor([&] { return page["card"]->isVisible(); }, 2000));
    EXPECT_EQ(QStringLiteral("Pause"), page.text("cardTitle"));
    page.click("startButton");
    EXPECT_EQ(2, startPause.count());

    page.click("stopButton");
    EXPECT_EQ(1, stop.count());
    EXPECT_EQ(QStringLiteral("Training beendet"), page.text("cardTitle"));
    page.click("simulationButton");
    EXPECT_TRUE(QTest::qWaitFor([&] { return page["devicesPage"]; }, 2000));
    EXPECT_FALSE(manager.device());
}

TEST_F(MobeatzShellTest, SimulatesABikeWhoseLevelOnlyTheHandChanges) {
    MobeatzApp app(&manager);
    Page page("MobeatzShell.qml", {{QStringLiteral("app"), QVariant::fromValue(&app)}}, portrait);
    page.click("bikeSimulationButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= 2; }, 5000));
    EXPECT_TRUE(app.live()->simulated());
    ASSERT_EQ(BIKE, manager.device()->deviceType());
    EXPECT_FALSE(app.resistance()->controllable());

    const double before = app.live()->metric(QStringLiteral("resistance"))->value();
    page.clickMore("simulatedLevelMore");
    page.click("simulatedLevelMore");
    EXPECT_TRUE(page["moreMenu"]); // to turn on
    EXPECT_TRUE(QTest::qWaitFor([&] { return app.live()->metric(QStringLiteral("resistance"))->value() == before + 2; }, 3000));
    page.click("simulatedLevelLess");
    EXPECT_TRUE(QTest::qWaitFor([&] { return app.live()->metric(QStringLiteral("resistance"))->value() == before + 1; }, 3000));

    app.stopSimulation();
    EXPECT_FALSE(manager.device());
    app.startSimulation();
    ASSERT_TRUE(manager.device());
    EXPECT_EQ(ELLIPTICAL, manager.device()->deviceType());
    ASSERT_TRUE(QTest::qWaitFor([&] { return page["moreButton"] && page["moreButton"]->isVisible(); }, 5000));
    page.click("moreButton");
    QTest::qWait(50);
    EXPECT_FALSE(page["simulatedLevelMore"]->isVisible());
}

TEST_F(MobeatzShellTest, SearchesForARealTrainerAfterTheAppWasClosedInASimulation) {
    {
        MobeatzApp app(&manager);
        app.startSimulation();
        EXPECT_TRUE(QSettings().value(QZSettings::fakedevice_elliptical).toBool());
    }
    MobeatzApp next(&manager);
    EXPECT_FALSE(QSettings().value(QZSettings::fakedevice_elliptical).toBool());
}

TEST_F(MobeatzShellTest, LeavesTheHomePageOfQzReachable) {
    MobeatzApp app(&manager);
    Page page("MobeatzShell.qml", {{QStringLiteral("app"), QVariant::fromValue(&app)}}, landscape);
    page.click("classicButton");
    EXPECT_FALSE(page["devicesPage"]);
    page.click("backButton");
    EXPECT_TRUE(page["devicesPage"]);
}

// ---- Pictures to look at, see tools/mobeatz/test.sh shots

TEST_F(MobeatzViewTest, ScreenshotsOfLandscape) {
    // name, seconds of the simulation, time window
    const QVector<std::tuple<const char *, int, int>> pictures{
        {"landschaft-start", 25, 300},       {"landschaft-intervall-5min", 655, 300},
        {"landschaft-intervall-1min", 655, 60}, {"landschaft-erholung-15min", 1125, 900},
        {"landschaft-2h-alles", 7200, 0}};
    for (const auto &[name, seconds, window] : pictures) {
        LiveState state;
        fakeelliptical device(false, false, true);
        for (int i = 0; i < seconds; i++) {
            device.advance(1);
            state.update(&device);
        }
        QSettings().setValue(QStringLiteral("mobeatz/time_window"), window);
        EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")), QLatin1String(name),
                                      {{QStringLiteral("live"), QVariant::fromValue(&state)}}));
    }
    StaticTrainer missing(qQNaN(), qQNaN(), 62, qQNaN()), high(888, 188, 188, 72);
    high.setSeconds(4000);
    live.update(&missing);
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")),
                                  QStringLiteral("landschaft-fehlende-werte"), properties()));
    live.update(&high);
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")),
                                  QStringLiteral("landschaft-dreistellig-maximum"), properties()));
}

TEST_F(MobeatzShellTest, ScreenshotsOfTheStartPage) {
    MobeatzApp app(&manager);
    const QUrl shell(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml"));
    const QVariantMap properties{{QStringLiteral("app"), QVariant::fromValue(&app)}};
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("start-ohne-trainer"), properties));
    app.startSimulation();
    ASSERT_TRUE(manager.device());
    static_cast<fakeelliptical *>(manager.device())->advance(500);
    manager.device()->setPaused(true);
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("start-pause"), properties));
    app.stopSimulation();
    app.startSimulation(true);
    static_cast<SimulatedBike *>(manager.device())->advance(500);
    app.live()->update(manager.device());
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("rad"), properties));
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")), QStringLiteral("rad-mehr"),
                                  {{QStringLiteral("live"), QVariant::fromValue(app.live())},
                                   {QStringLiteral("evaluation"), QVariant::fromValue(app.evaluation())},
                                   {QStringLiteral("templates"), true},
                                   {QStringLiteral("simulatedLevel"), app.simulatedLevel()},
                                   {QStringLiteral("moreOpen"), true}}));
}
