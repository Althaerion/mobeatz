#include "Tools/testsettings.h"
#include "body.h"
#include "devices/bluetooth.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "mobeatzapp.h"
#include "screenshot.h"
#include "shell.h"
#include "viewchecks.h"

#include <gtest/gtest.h>

namespace {


/** The start page with the simulator, the way of the person to the control by the pulse. */
class MobeatzPulseControlViewTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPulseControlView")};
    QScopedPointer<bluetooth> manager;
    QScopedPointer<MobeatzApp> app;
    fakeelliptical *trainer = nullptr;

    void train(bool on) {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), on);
        settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
        settings.qsettings.setValue(QStringLiteral("mobeatz/pulse_target"), 130);
        settings.qsettings.setValue(QStringLiteral("mobeatz/pulse_maximum_level"), 10);
        settings.qsettings.setValue(HeartZones::maximumKey, 180);
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.sync();
        settings.activate();
        manager.reset(new bluetooth(false, QString(), true, true, 200, true, false, 4, 1.0, false));
        manager->homeformLoaded = true;
        app.reset(new MobeatzApp(manager.data()));
        app->startSimulation();
        trainer = dynamic_cast<fakeelliptical *>(manager->device());
        ASSERT_TRUE(trainer);
        trainer->setPaused(false);
        trainer->advance(100);
        ASSERT_TRUE(QTest::qWaitFor([this] { return app->live()->running() && app->live()->seconds() >= 100; }, 3000));
    }
    void TearDown() override {
        if (app)
            app->live()->pulseControl()->stop();
    }
    static QRectF box(const Shell &shell, const char *name) {
        QQuickItem *item = shell[name];
        return item ? item->mapRectToScene(QRectF(0, 0, item->width(), item->height())) : QRectF();
    }
    /** Half an hour of a person with changing power and cadence. */
    static PulseModel learned() {
        PulseModel model;
        Heart heart({"usual", 320, 20, 10, 25, 40, 0});
        model.begin();
        for (int second = 0; second < 1800; second++) {
            const double power = 90 + 20 * (second / 240 % 4), cadence = second / 480 % 2 ? 120 : 90;
            model.measured(power, cadence, std::round(heart.second(power, cadence)));
        }
        return model;
    }
    static bool shown(const Shell &shell, const char *name) { return shell[name] && shell[name]->isVisible(); }
};

TEST_F(MobeatzPulseControlViewTest, IsNowhereToBeSeenAsLongAsTheFunctionIsOff) {
    train(false);
    Shell shell(*app, landscape);
    EXPECT_TRUE(shown(shell, "resistanceBar"));
    EXPECT_FALSE(shown(shell, "resistanceMode_pulse"));
    EXPECT_FALSE(app->live()->pulseControl()->start());
}

TEST_F(MobeatzPulseControlViewTest, ComesAndGoesWithTheSwitchInTheRunningTraining) {
    train(false);
    Shell shell(*app, landscape);
    EXPECT_EQ(QStringList(), app->functions()->switchOn("pulseControl")) << "no restart needed";
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "resistanceMode_pulse"); }, 2000));
    EXPECT_TRUE(app->live()->pulseControl()->start());
    app->functions()->switchOff("pulseControl");
    ASSERT_TRUE(QTest::qWaitFor([&] { return !shown(shell, "resistanceMode_pulse"); }, 2000));
    EXPECT_EQ(PulseControl::Off, app->live()->pulseControl()->state());
}

TEST_F(MobeatzPulseControlViewTest, ThePageClosesWithTheFunctionWithoutABindingLoop) {
    train(true);
    Shell shell(*app, landscape);
    QStringList warnings;
    QObject::connect(&shell.engine, &QQmlEngine::warnings, [&](const QList<QQmlError> &all) {
        for (const QQmlError &one : all)
            warnings.append(one.toString());
    });
    shell.item->setProperty("pulseControlOpen", true);
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "pulseControlPage"); }, 2000));
    shell.item->setProperty("classic", true); // the bar is gone, and the page with it
    QTest::qWait(100);
    EXPECT_FALSE(shown(shell, "pulseControlPage"));
    shell.item->setProperty("classic", false);
    QTest::qWait(100);
    EXPECT_FALSE(shown(shell, "pulseControlPage")) << "it does not come back by itself";
    EXPECT_EQ("", warnings.join('\n').toStdString());
}

TEST_F(MobeatzPulseControlViewTest, IsSwitchedOnOnItsPageAndStoppedWithOneTap) {
    train(true);
    PulseControl &control = *app->live()->pulseControl();
    for (const QSize &size : {landscape, portrait}) {
        Shell shell(*app, size);
        shell.click("resistanceMode_pulse");
        EXPECT_EQ("Start", shell.text("resistanceButton"));
        EXPECT_EQ("130", shell.text("resistanceTargetValue"));
        shell.click("resistanceButton");
        EXPECT_TRUE(shown(shell, "pulseControlWarning"));
        shell.click("pulseControlSwitch");
        EXPECT_EQ(PulseControl::Active, control.state());
        EXPECT_FALSE(shown(shell, "pulseControlPage"));
        EXPECT_EQ("Stopp", shell.text("resistanceButton"));
        shell.click("resistanceTargetLess");
        EXPECT_EQ(129, control.target());
        shell.click("resistanceTargetMore");
        shell.click("resistanceButton");
        EXPECT_EQ(PulseControl::Off, control.state());
        EXPECT_EQ(ResistanceControl::Nobody, app->resistance()->owner());
        shell.click("resistanceMode_hand");
    }
}

TEST_F(MobeatzPulseControlViewTest, ShowsAnInterventionAndPausesWithTheTraining) {
    train(true);
    PulseControl &control = *app->live()->pulseControl();
    Shell shell(*app, landscape);
    ASSERT_TRUE(control.start());
    QTest::qWait(1500); // the simulator takes the level of the start with its next second
    trainer->pressResistance(3);
    ASSERT_TRUE(QTest::qWaitFor([&] { return control.state() == PulseControl::Paused; }, 6000));
    EXPECT_EQ("Pausiert: Stufe 3 von Hand gewählt", shell.text("resistanceStatus"));

    shell.click("resistanceButton"); // Weiter
    ASSERT_EQ(PulseControl::Active, control.state());
    shell.click("resistanceLevelMore");
    EXPECT_EQ(PulseControl::Paused, control.state());
    EXPECT_EQ("Pausiert: Stufe 4 von Hand gewählt", shell.text("resistanceStatus"));
    ASSERT_TRUE(control.start());
    trainer->setPaused(true);
    ASSERT_TRUE(QTest::qWaitFor([&] { return control.state() == PulseControl::Paused; }, 2000));
    EXPECT_TRUE(control.lastText().contains("Training angehalten"));
}

TEST_F(MobeatzPulseControlViewTest, SaysHowWellItKnowsThePerson) {
    train(true);
    Shell shell(*app, portrait);
    shell.item->setProperty("pulseControlOpen", true);
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "pulseKnowledge"); }, 2000));
    EXPECT_TRUE(shell.text("pulseKnowledge").startsWith("Lernt noch: ")) << qPrintable(shell.text("pulseKnowledge"));
    app->live()->pulseControl()->setLearned(learned());
    app->live()->pulseControl()->trainingStarted();
    EXPECT_TRUE(shell.text("pulseKnowledge").startsWith("Kennt deinen Puls: 168 Werte aus Watt, Tritt und Puls, erwarteter Fehler ± "))
        << qPrintable(shell.text("pulseKnowledge"));
}

TEST_F(MobeatzPulseControlViewTest, SaysWhyItCannotBeSwitchedOnAndLetsTheNumbersBeChanged) {
    train(true);
    PulseControl &control = *app->live()->pulseControl();
    control.setMaximumLevel(5); // the simulator is on 6
    Shell shell(*app, portrait);
    shell.click("resistanceMode_pulse");
    shell.click("resistanceButton");
    EXPECT_TRUE(shell.text("pulseControlRefusal").contains("Stufe 6"));
    EXPECT_FALSE(shell["pulseControlSwitch"]->isEnabled());
    shell.click("pulseMaximumLevelMore");
    EXPECT_EQ(6, control.maximumLevel());
    EXPECT_TRUE(shell["pulseControlSwitch"]->isEnabled());
    shell.click("pulseTargetLess");
    EXPECT_EQ(129, control.target());
    shell.click("pulseIntervalLess");
    EXPECT_EQ(25, control.interval());
    shell.click("pulseWindowMore");
    EXPECT_EQ(6, control.window());
    shell.click("pulseDelayMore");
    EXPECT_EQ(40, control.delay());

    QVariant handled;
    QMetaObject::invokeMethod(shell.item.data(), "goBack", Q_RETURN_ARG(QVariant, handled));
    EXPECT_TRUE(handled.toBool());
    EXPECT_FALSE(shown(shell, "pulseControlPage"));
}

// In every view the same place, over nothing else
TEST_F(MobeatzPulseControlViewTest, StandsBesideEveryViewAndCoversNothing) {
    train(true);
    ASSERT_TRUE(app->live()->pulseControl()->start());
    const QList<QPair<const char *, QVector<const char *>>> views{
        {"landscape", {"fieldTime", "fieldMain", "field0", "field1", "field2", "sun"}},
        {"orbit", {"fieldTime", "field0", "field1", "field2", "field3", "orbit"}},
        {"mountains", {"fieldTime", "field0", "field1", "field2", "field3", "field4", "mark"}},
        {"ladder", {"fieldTime", "field0", "field1", "field2", "field3"}},
        {"map", {"fieldTime", "field0", "field1", "field2", "field3", "field4", "plot"}},
        {"cycling", {"fieldTime", "field0", "field1", "field2", "ftpMissing", "pulse"}},
        {"poster", {"fieldTime", "field0", "field1", "field2", "field3"}},
        {"core", {"fieldTime", "field0", "field1", "field2", "field3"}},
        {"comic", {"fieldTime", "field0", "field1", "field2", "field3", "pulse", "zoneName"}},
        {"horizont", {"fieldTime", "field0", "field1", "field2", "field3", "pulse", "zoneName"}}};
    for (const auto &view : views) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view.first));
        for (const auto &[size, extra] : {std::pair(landscape, false), {portrait, false}, {landscape, true}, {portrait, true}}) {
            switchExtraFields(settings.qsettings, extra);
            Shell shell(*app, size);
            QTest::qWait(100);
            ASSERT_TRUE(shown(shell, "resistanceBar"));
            const QRectF bar = box(shell, "resistanceBar");
            QVector<const char *> parts = view.second;
            if (extra)
                parts << "extraField1" << "extraField2";
            if (qstrcmp(view.first, "map") != 0) // stands beside the badge, within the box around the buttons
                parts.append("controls");
            for (int i = 0; i < parts.size(); i++) {
                ASSERT_TRUE(shell[parts.at(i)]) << view.first << " " << parts.at(i);
                const QRectF part = box(shell, parts.at(i));
                EXPECT_FALSE(bar.intersects(part)) << view.first << " " << parts.at(i) << " " << size.width();
                EXPECT_TRUE(QRectF(QPointF(0, 0), size).contains(part)) << view.first << " " << parts.at(i) << " " << size.width();
                for (int k = 0; k < i; k++)
                    EXPECT_FALSE(part.intersects(box(shell, parts.at(k))))
                        << view.first << " " << parts.at(i) << " over " << parts.at(k) << " " << size.width();
            }
        }
    }
}

// The buttons of a pause stand beside it too
TEST_F(MobeatzPulseControlViewTest, StaysClearOfTheMenuInAPause) {
    train(true);
    trainer->setPaused(true);
    QTest::qWait(300);
    for (const QSize &size : {landscape, portrait}) {
        Shell shell(*app, size);
        ASSERT_TRUE(shown(shell, "menuButton") && shown(shell, "resistanceBar"));
        for (const char *button : {"menuButton", "chooseTemplateButton"})
            EXPECT_FALSE(box(shell, "resistanceBar").intersects(box(shell, button))) << button << " " << size.width();
    }
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml")), QStringLiteral("pulsregelung-pause"),
                                  {{QStringLiteral("app"), QVariant::fromValue(app.data())}}));
}

TEST_F(MobeatzPulseControlViewTest, IsPictured) {
    train(true);
    PulseControl &control = *app->live()->pulseControl();
    const QUrl shell(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml"));
    const QVariantMap properties{{QStringLiteral("app"), QVariant::fromValue(app.data())}};
    QVariantMap page = properties;
    page[QStringLiteral("pulseControlOpen")] = true;
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("pulsregelung-seite"), page));
    control.setLearned(learned());
    app->live()->pulseControl()->trainingStarted();
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("pulsregelung-seite-gelernt"), page));
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("pulsregelung-aus"), properties));
    ASSERT_TRUE(control.start());
    for (const char *view : {"landscape", "orbit", "ladder", "poster", "core", "mountains", "map", "cycling", "comic", "horizont"}) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
        settings.qsettings.sync();
        EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("pulsregelung-aktiv-") + QLatin1String(view), properties));
    }
    trainer->pressResistance(3);
    ASSERT_TRUE(QTest::qWaitFor([&] { return control.state() == PulseControl::Paused; }, 6000));
    EXPECT_TRUE(Screenshot().save(shell, QStringLiteral("pulsregelung-eingriff"), properties));
}

TEST_F(MobeatzPulseControlViewTest, IsPicturedWithTheExtraFields) {
    train(true);
    switchExtraFields(settings.qsettings, true);
    ASSERT_TRUE(app->live()->pulseControl()->start());
    for (const char *view : {"landscape", "orbit", "ladder", "poster", "core", "mountains", "map", "cycling", "comic", "horizont"}) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
        settings.qsettings.sync();
        EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml")), QStringLiteral("pulsregelung-zusatzfelder-") + QLatin1String(view),
                                      {{QStringLiteral("app"), QVariant::fromValue(app.data())}}));
    }
}

} // namespace
