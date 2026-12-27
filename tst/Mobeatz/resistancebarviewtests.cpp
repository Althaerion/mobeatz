#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "driveraccess.h"
#include "matrixpackets.h"
#include "mobeatzapp.h"
#include "screenshot.h"
#include "shell.h"
#include "trainerdriver.h"
#include "viewchecks.h"

#include <gtest/gtest.h>

namespace {

/** The start page with a simulated trainer, all functions as at first. */
class MobeatzResistanceBarViewTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzResistanceBarView")};
    QScopedPointer<bluetooth> manager;
    QScopedPointer<MobeatzApp> app;

    void train(bool bike = false) {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
        settings.qsettings.setValue(QStringLiteral("mobeatz/ftp"), 200);
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.sync();
        settings.activate();
        manager.reset(new bluetooth(false, QString(), true, true, 200, true, false, 4, 1.0, false));
        manager->homeformLoaded = true;
        app.reset(new MobeatzApp(manager.data()));
        app->resistance()->allow(ResistanceControl::Nobody);
        app->startSimulation(bike);
        ASSERT_TRUE(manager->device());
        manager->device()->setPaused(false);
        ASSERT_TRUE(QTest::qWaitFor([this] { return app->live()->running() && app->live()->seconds() >= 1; }, 5000));
    }
    void TearDown() override {
        if (app)
            app->resistance()->allow(ResistanceControl::Nobody);
    }
    static bool shown(const Shell &shell, const char *name) { return shell[name] && shell[name]->isVisible(); }
    /** Names of all buttons on the screen, sorted. */
    static QStringList buttons(QQuickItem *item) {
        if (!item->isVisible())
            return {};
        QStringList all;
        if (item->inherits("QQuickAbstractButton"))
            all << item->objectName();
        for (QQuickItem *child : item->childItems())
            all += buttons(child);
        all.sort();
        return all;
    }
};

TEST_F(MobeatzResistanceBarViewTest, MinusAndPlusSetTheLevelOfTheTrainer) {
    train();
    for (const QSize &size : {landscape, portrait}) {
        Shell shell(*app, size);
        const int before = app->resistanceBar()->level();
        EXPECT_EQ(QString::number(before), shell.text("resistanceLevelValue"));
        shell.click("resistanceLevelMore");
        shell.click("resistanceLevelMore");
        EXPECT_EQ(QString::number(before + 2), shell.text("resistanceLevelValue"));
        EXPECT_TRUE(QTest::qWaitFor([&] { return manager->device()->currentResistance().value() == before + 2; }, 3000));
        shell.click("resistanceLevelLess");
        EXPECT_TRUE(QTest::qWaitFor([&] { return manager->device()->currentResistance().value() == before + 1; }, 3000));
    }
}

TEST_F(MobeatzResistanceBarViewTest, TheHighestLevelIsSetOnItsPage) {
    train();
    for (const QSize &size : {landscape, portrait}) {
        app->resistance()->setMaximumLevel(app->resistanceBar()->level() + 2);
        Shell shell(*app, size);
        shell.click("resistanceButton");
        ASSERT_TRUE(shown(shell, "resistancePage"));
        shell.click("maximumLevelLess");
        QVariant handled;
        QMetaObject::invokeMethod(shell.item.data(), "goBack", Q_RETURN_ARG(QVariant, handled));
        EXPECT_FALSE(shown(shell, "resistancePage"));
        EXPECT_EQ(QStringLiteral("max. %1").arg(app->resistanceBar()->level() + 1), shell.text("resistanceButton"));
        shell.click("resistanceLevelMore");
        EXPECT_FALSE(shell["resistanceLevelMore"]->isEnabled());
        EXPECT_TRUE(shell["resistanceLevelLess"]->isEnabled());
    }
}

TEST_F(MobeatzResistanceBarViewTest, ATrainerThatCannotBeControlledHasNoBar) {
    train(true);
    Shell shell(*app, landscape);
    QTest::qWait(300);
    EXPECT_FALSE(shown(shell, "resistanceBar"));
    EXPECT_EQ(landscape.width(), shell["pages"]->width()) << "the views have the whole screen";
}

TEST_F(MobeatzResistanceBarViewTest, EveryViewHasOnlyPauseMoreAndTheBar) {
    train();
    for (const char *view : {"landscape", "orbit", "poster", "core", "mountains", "ladder", "map", "cycling", "comic", "horizont"}) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
        settings.qsettings.sync();
        for (const QSize &size : {landscape, portrait}) {
            Shell shell(*app, size);
            QTest::qWait(50);
            QStringList expected{"moreButton", "pauseButton", "resistanceButton", "resistanceLevelLess", "resistanceLevelMore", "resistanceMode_hand"};
            if (shown(shell, "ftpButton")) // Cycling asks for the FTP
                expected.prepend("ftpButton");
            EXPECT_EQ(expected.join(' ').toStdString(), buttons(shell.item.data()).join(' ').toStdString()) << view << " " << size.width();
        }
    }
}

// All parts within the bar and beside each other, also with the longest sentences
TEST_F(MobeatzResistanceBarViewTest, ItsPartsStandApart) {
    train();
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/powerHold"), true);
    settings.qsettings.sync();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->resistanceBar()->modes().size() == 3; }, 2000));
    for (const char *mode : {"hand", "power", "pulse"}) {
        app->resistanceBar()->choose(mode);
        for (const QSize &size : {landscape, portrait, QSize(411, 891), QSize(360, 640)}) { // also narrow phones
            Shell shell(*app, size);
            QTest::qWait(50);
            if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
                EXPECT_TRUE(shell.window.grabWindow().save(QStringLiteral("%1/leiste-%2-%3.png").arg(
                    qEnvironmentVariable("MOBEATZ_SHOTS"), QLatin1String(mode)).arg(size.width())));
            shell["resistanceStatus"]->setProperty("text", "Der Trainer steht auf Stufe 12, das ist über der Höchststufe.");
            QVector<const char *> parts{"resistanceMode_hand", "resistanceMode_power", "resistanceMode_pulse", "resistanceLevel", "resistanceStatus", "resistanceButton"};
            if (qstrcmp(mode, "hand") != 0)
                parts << "resistanceTarget";
            EXPECT_FALSE(shell["resistanceStatus"]->property("truncated").toBool()) << mode << " " << size.width();
            for (int i = 0; i < parts.size(); i++) {
                ASSERT_TRUE(shown(shell, parts.at(i))) << parts.at(i);
                const QRectF part = boxOf(shell[parts.at(i)]);
                EXPECT_TRUE(boxOf(shell["resistanceBar"]).contains(part)) << parts.at(i) << " " << size.width();
                EXPECT_GE(part.height(), 48) << parts.at(i);
                for (int k = 0; k < i; k++)
                    EXPECT_FALSE(part.intersects(boxOf(shell[parts.at(k)]))) << parts.at(i) << " over " << parts.at(k) << " " << size.width();
            }
        }
    }
}

TEST_F(MobeatzResistanceBarViewTest, WattHaltenIsChosenStartedAndStoppedByTouch) {
    train();
    PowerControl *power = app->live()->powerControl();
    for (const QSize &size : {landscape, portrait}) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/powerHold"), true);
        settings.qsettings.sync();
        ASSERT_TRUE(QTest::qWaitFor([&] { return app->resistanceBar()->modes().size() == 2; }, 2000));
        power->setTarget(100);
        power->setMaximumLevel(20);
        Shell shell(*app, size);
        shell.click("resistanceMode_power");
        EXPECT_EQ("100", shell.text("resistanceTargetValue").toStdString());
        shell.click("resistanceTargetMore");
        EXPECT_EQ(105, power->target());
        EXPECT_EQ("Start", shell.text("resistanceButton").toStdString());
        shell.click("resistanceButton");
        ASSERT_TRUE(shown(shell, "powerControlPage"));
        shell.click("powerTargetMore");
        shell.click("powerMaximumLevelLess");
        shell.click("powerWindowMore");
        EXPECT_EQ(110, power->target());
        EXPECT_EQ(19, power->maximumLevel());
        EXPECT_EQ(6, power->window());
        power->setWindow(5);
        ASSERT_TRUE(QTest::qWaitFor([&] { return power->refusal().isEmpty(); }, 3000)) << qPrintable(power->refusal());
        shell.click("powerControlSwitch");
        EXPECT_FALSE(shown(shell, "powerControlPage"));
        EXPECT_EQ(PowerControl::Active, power->state());
        EXPECT_EQ("Stopp", shell.text("resistanceButton").toStdString());
        shell.click("resistanceLevelLess");
        EXPECT_EQ(PowerControl::Paused, power->state());
        EXPECT_EQ("Weiter", shell.text("resistanceButton").toStdString());
        ASSERT_TRUE(QTest::qWaitFor([&] { return power->refusal().isEmpty(); }, 3000)) << qPrintable(power->refusal());
        shell.click("resistanceButton");
        EXPECT_EQ(PowerControl::Active, power->state());
        shell.click("resistanceButton");
        EXPECT_EQ(PowerControl::Off, power->state());

        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/powerHold"), false);
        settings.qsettings.sync();
        EXPECT_TRUE(QTest::qWaitFor([&] { return !shell["resistanceMode_power"]; }, 2000)) << "switched off, nothing of it is to be seen";
        EXPECT_FALSE(shown(shell, "resistanceTarget"));
    }
}

/** The cross trainer in the studio: it reports its level, but its Bluetooth has nothing to send one to. */
class MobeatzBarWithoutControlPointTest : public MobeatzResistanceBarViewTest {
  protected:
    using Access = TreadmillHeartRateTestAccess;
    ypooelliptical *trainer = nullptr;
    QTimer sender;
    MatrixPackets::Second packet; // sent now, level 11, 60 rpm

    void connectStudio() {
        train();
        app->devices()->releaseTrainer(); // the simulated one
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/powerHold"), true);
        settings.qsettings.sync();
        const QBluetoothDeviceInfo info(QBluetoothAddress(QStringLiteral("AA:00:00:00:00:01")), MatrixPackets::name, 0);
        TrainerDriver::choose(info.address(), info.name(), TrainerDriver::crossTrainer);
        manager->mobeatzGate.trainer = info.address();
        manager->deviceDiscovered(info);
        trainer = dynamic_cast<ypooelliptical *>(manager->device());
        ASSERT_TRUE(trainer);
        Access::replaceBluetooth(*trainer);
        Access::servicesDiscovered(*trainer);
        QObject::connect(&sender, &QTimer::timeout, [this] { Access::feed(*trainer, MatrixPackets::crossTrainerData(packet)); });
        sender.start(200);
        ASSERT_TRUE(QTest::qWaitFor([&] { return app->resistanceBar()->modes().size() == 3 && app->resistanceBar()->level() > 0; }, 5000));
    }
};

TEST_F(MobeatzBarWithoutControlPointTest, OnlyTheHandSaysThatItTakesNoLevels) {
    connectStudio();
    const QSize smallPhone(360, 640);
    for (const char *mode : {"hand", "power", "pulse"}) {
        app->resistanceBar()->choose(mode);
        for (const QSize &size : {landscape, portrait, smallPhone.transposed(), smallPhone}) {
            Shell shell(*app, size);
            QTest::qWait(300);
            const std::string where = QStringLiteral("%1 %2 x %3").arg(mode).arg(size.width()).arg(size.height()).toStdString();
            QQuickItem *status = shell["resistanceStatus"];
            ASSERT_TRUE(status) << where;
            EXPECT_EQ(qstrcmp(mode, "hand") == 0, shell.text("resistanceStatus").contains(app->resistance()->refusal())) << where;
            EXPECT_FALSE(status->property("truncated").toBool()) << where;
            EXPECT_GE(status->height(), status->property("contentHeight").toDouble()) << where;
            EXPECT_GE(status->width(), status->property("contentWidth").toDouble()) << where;
            if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
                EXPECT_TRUE(shell.window.grabWindow().save(QStringLiteral("%1/keine-stufen-%2-%3x%4.png").arg(
                    qEnvironmentVariable("MOBEATZ_SHOTS"), QLatin1String(mode)).arg(size.width()).arg(size.height())));
        }
    }
}

// From the first tap to the wanted level, and nothing goes to the trainer
TEST_F(MobeatzBarWithoutControlPointTest, WattHaltenSaysTheLevelInstead) {
    connectStudio();
    PowerControl *power = app->live()->powerControl();
    power->setTarget(130); // it sends 100 W
    power->setMaximumLevel(25);
    app->functions()->switchOff("announcements");
    const QSize smallPhone(360, 640);
    for (const QSize &size : {landscape, portrait, smallPhone.transposed(), smallPhone}) {
        SCOPED_TRACE(size.width());
        packet = {};
        Shell shell(*app, size);
        shell.click("resistanceMode_power");
        shell.click("resistanceButton");
        ASSERT_TRUE(shown(shell, "powerControlPage"));
        EXPECT_TRUE(shell["powerGuides"]->property("checked").toBool()) << "by itself";
        EXPECT_FALSE(shell["powerGuides"]->isEnabled()) << "there is no other way";
        if (size == landscape) { // the first time
            EXPECT_TRUE(shown(shell, "powerGuidesSilently"));
            shell.click("powerGuidesAloud");
            EXPECT_TRUE(Announcements::tellsLevels());
        }
        EXPECT_FALSE(shown(shell, "powerGuidesSilently"));
        ASSERT_TRUE(QTest::qWaitFor([&] { return power->refusal().isEmpty(); }, 5000)) << qPrintable(power->refusal());
        QMetaObject::invokeMethod(shell["powerControlSwitch"], "clicked"); // below on a small phone
        ASSERT_EQ(PowerControl::Active, power->state());
        ASSERT_TRUE(shown(shell, "resistanceGuide"));
        EXPECT_FALSE(shown(shell, "resistanceLevel"));
        EXPECT_EQ("Stopp", shell.text("resistanceButton").toStdString());

        const auto look = [&](int wanted, const char *missing, const char *name) {
            app->resistance()->request(ResistanceControl::Power, wanted); // sooner than it would find out
            QTest::qWait(300);
            EXPECT_EQ(QString::number(wanted), shell.text("resistanceWanted"));
            EXPECT_EQ(missing, shell.text("resistanceMissing").toStdString());
            for (const char *part : {"resistanceWanted", "resistanceMissing"}) {
                EXPECT_LE(shell[part]->property("contentWidth").toDouble(), shell[part]->width()) << part;
                EXPECT_FALSE(shell[part]->property("truncated").toBool()) << part;
            }
            const QRectF guide = boxOf(shell["resistanceGuide"]);
            EXPECT_TRUE(boxOf(shell["resistanceBar"]).contains(guide));
            for (const char *part : {"resistanceMode_pulse", "resistanceTarget", "resistanceStatus", "resistanceButton"})
                EXPECT_FALSE(guide.intersects(boxOf(shell[part]))) << part;
            if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
                EXPECT_TRUE(shell.window.grabWindow().save(QStringLiteral("%1/halbautomatik-%2-%3x%4.png").arg(
                    qEnvironmentVariable("MOBEATZ_SHOTS"), QLatin1String(name)).arg(size.width()).arg(size.height())));
        };
        look(14, "noch +3", "mehr");
        packet.level = 140; // the person sets it
        packet.watt = 130;
        ASSERT_TRUE(QTest::qWaitFor([&] { return app->resistanceBar()->missing() == QStringLiteral("passt"); }, 3000));
        look(14, "passt", "passt");
        packet.watt = 200;
        look(9, "noch −5", "weniger");
        EXPECT_EQ(PowerControl::Active, power->state()) << qPrintable(power->lastText());
        shell.click("resistanceButton");
        EXPECT_EQ(PowerControl::Off, power->state());
        EXPECT_TRUE(shown(shell, "resistanceLevel"));
        shell.click("resistanceMode_hand");
    }
    EXPECT_EQ(0, trainer->lastRequestedResistance().value()) << "the driver was never asked to send one";
}

TEST_F(MobeatzResistanceBarViewTest, OnATrainerThatTakesLevelsThePersonCanChooseToHearThem) {
    train();
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/powerHold"), true);
    settings.qsettings.sync();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->resistanceBar()->modes().size() == 2; }, 2000));
    PowerControl *power = app->live()->powerControl();
    power->setMaximumLevel(25);
    Shell shell(*app, portrait);
    shell.click("resistanceMode_power");
    shell.click("resistanceButton");
    EXPECT_FALSE(shell["powerGuides"]->property("checked").toBool()) << "as before";
    shell.click("powerGuides");
    EXPECT_TRUE(shell["powerGuides"]->property("checked").toBool());
    ASSERT_TRUE(QTest::qWaitFor([&] { return power->refusal().isEmpty(); }, 3000)) << qPrintable(power->refusal());
    shell.click("powerControlSwitch");
    EXPECT_TRUE(shown(shell, "resistanceGuide"));
    EXPECT_TRUE(app->resistance()->guiding());
    shell.item->setProperty("powerControlOpen", true);
    QTest::qWait(50);
    EXPECT_FALSE(shell["powerGuides"]->isEnabled()) << "not while it is on";
    shell.click("powerControlSwitch");
    shell.click("powerGuides");
    EXPECT_FALSE(app->resistance()->guides());
}

// To look at, see tools/mobeatz/test.sh shots
TEST_F(MobeatzResistanceBarViewTest, EveryViewIsPicturedWithTheBar) {
    if (!qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
        GTEST_SKIP();
    train();
    dynamic_cast<fakeelliptical *>(manager->device())->advance(600);
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/powerHold"), true);
    settings.qsettings.sync();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->resistanceBar()->modes().size() == 3 && app->live()->seconds() >= 600; }, 5000));
    app->live()->powerControl()->setMaximumLevel(25);
    app->live()->pulseControl()->setMaximumLevel(25);
    const QVector<std::pair<QString, ResistanceMode *>> modes{
        {QStringLiteral("hand"), nullptr}, {QStringLiteral("watt"), app->live()->powerControl()}, {QStringLiteral("puls"), app->live()->pulseControl()}};
    for (const auto &[name, regulation] : modes) {
        app->resistanceBar()->choose(regulation ? regulation->id() : QStringLiteral("hand"));
        if (regulation) {
            ASSERT_TRUE(QTest::qWaitFor([&, mode = regulation] { return mode->refusal().isEmpty(); }, 5000)) << qPrintable(regulation->refusal());
            ASSERT_TRUE(regulation->start());
        }
        for (const char *view : {"landscape", "orbit", "poster", "core", "mountains", "ladder", "map", "cycling", "comic", "horizont"}) {
            settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
            settings.qsettings.sync();
            for (const QSize &size : {landscape, portrait}) {
                Shell shell(*app, size);
                QTest::qWait(300);
                EXPECT_TRUE(shell.window.grabWindow().save(QStringLiteral("%1/%2-%3-%4.png").arg(
                    qEnvironmentVariable("MOBEATZ_SHOTS"), name, QLatin1String(view), size == landscape ? QStringLiteral("quer") : QStringLiteral("hochkant"))));
            }
        }
    }
}

TEST_F(MobeatzResistanceBarViewTest, IsPictured) {
    train();
    const QUrl shell(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml"));
    const QVariantMap properties{{QStringLiteral("app"), QVariant::fromValue(app.data())}};
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("leiste-hand"), properties));
    QVariantMap page = properties;
    page[QStringLiteral("resistanceOpen")] = true;
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("leiste-seite"), page));
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/powerHold"), true);
    settings.qsettings.sync();
    ASSERT_TRUE(QTest::qWaitFor([&] { return app->resistanceBar()->modes().size() == 3; }, 2000));
    app->resistanceBar()->choose(QStringLiteral("power"));
    app->live()->powerControl()->start();
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("leiste-watt"), properties));
    app->resistanceBar()->step(1);
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("leiste-watt-pausiert"), properties));
    page = properties;
    page[QStringLiteral("powerControlOpen")] = true;
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("leiste-watt-seite"), page));
    app->resistance()->setGuides(true);
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("leiste-watt-seite-ansagen"), page));
    app->resistance()->setGuides(false);
    app->resistanceBar()->choose(QStringLiteral("pulse"));
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("leiste-puls"), properties));
    app->live()->pulseControl()->start();
    app->resistanceBar()->step(1);
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("leiste-puls-pausiert"), properties));
}

} // namespace
