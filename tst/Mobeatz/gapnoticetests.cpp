#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "driveraccess.h"
#include "founddevices.h"
#include "matrixpackets.h"
#include "mobeatzapp.h"
#include "screenshot.h"
#include "shell.h"

#include <QDir>
#include <gtest/gtest.h>

namespace {

using Access = TreadmillHeartRateTestAccess;
const QSize landscape(952, 427), portrait(427, 952);

/** The start page in a training with a trainer whose connection breaks. */
class MobeatzGapNoticeTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzGapNotice")};
    QScopedPointer<bluetooth> manager;
    QScopedPointer<MobeatzApp> app;
    ypooelliptical *trainer = nullptr;
    QTimer sender, later;
    QMetaObject::Connection stayLong;
    int pulse = 120;

    void train() {
        activateForDevices(settings);
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
        settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
        settings.qsettings.setValue(QStringLiteral("mobeatz/pulse_maximum_level"), 20);
        settings.qsettings.sync();
        manager.reset(new bluetooth(false, QString(), true, true, 200, true, false, 4, 1.0, false));
        manager->homeformLoaded = true;
        app.reset(new MobeatzApp(manager.data()));
        app->devices()->problemOfPhone = [] { return QString(); };
        const QBluetoothDeviceInfo found = foundTrainer("AA:00:00:00:00:01");
        manager->deviceDiscovered(found);
        app->devices()->chooseTrainer(found.address().toString());
        trainer = dynamic_cast<ypooelliptical *>(manager->device());
        ASSERT_TRUE(trainer);
        Access::replaceBluetooth(*trainer);
        QObject::connect(&sender, &QTimer::timeout, [this] {
            if (manager->device() != trainer)
                return;
            MatrixPackets::Second second;
            second.level = 11; // this model sends whole ones
            if (trainer->connected())
                Access::feed(*trainer, MatrixPackets::crossTrainerData(second));
            trainer->heartRate(uint8_t(pulse = pulse == 120 ? 121 : 120)); // from a belt
        });
        sender.start(200);
        ASSERT_TRUE(QTest::qWaitFor([this] { return app->live()->seconds() >= 2; }, 8000));
    }
    /** The connection is broken for so long, without waiting for it. */
    void loseLong() {
        Access::breakConnection(*trainer);
        const auto update = [this] {
            app->devices()->update(manager->device(), QDateTime::currentMSecsSinceEpoch() + 40000);
        };
        QObject::connect(&later, &QTimer::timeout, update);
        later.start(20);
        // The app updates with the real time once a second. The gap would be short again until the next timeout
        stayLong = QObject::connect(app->devices(), &DeviceSelection::changed, [this, update] {
            if (!app->devices()->lostLong())
                update();
        });
    }
    void findAgain() {
        later.stop();
        QObject::disconnect(stayLong);
        Access::restoreConnection(*trainer);
        ASSERT_TRUE(QTest::qWaitFor([this] { return app->live()->running(); }, 3000));
        QTest::qWait(500);
    }
    static bool shown(const Shell &shell, const char *name) { return shell[name] && shell[name]->isVisible(); }
    static QRectF box(const Shell &shell, const char *name) {
        QQuickItem *item = shell[name];
        return item ? item->mapRectToScene(QRectF(0, 0, item->width(), item->height())) : QRectF();
    }
    /** The bar tells the gap, readable and beside the view, without anything to set a level. */
    static void picture(Shell &shell, const QString &name) {
        const QRectF window(0, 0, shell.window.width(), shell.window.height()), bar = box(shell, "resistanceBar");
        EXPECT_TRUE(window.contains(bar)) << qPrintable(name);
        EXPECT_FALSE(bar.intersects(box(shell, "pages"))) << qPrintable(name) << " covers the view";
        for (const char *part : {"resistanceStatus", "resistanceButton"}) {
            ASSERT_TRUE(shown(shell, part)) << qPrintable(name) << " " << part;
            EXPECT_TRUE(bar.contains(box(shell, part))) << qPrintable(name) << " " << part;
        }
        EXPECT_FALSE(box(shell, "resistanceStatus").intersects(box(shell, "resistanceButton"))) << qPrintable(name);
        EXPECT_FALSE(shell["resistanceStatus"]->property("truncated").toBool()) << qPrintable(name);
        EXPECT_FALSE(shown(shell, "resistanceLevel")) << qPrintable(name);
        EXPECT_FALSE(shown(shell, "resistanceTarget")) << qPrintable(name);
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            shell.window.grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS")).filePath(name + ".png"));
    }
};

// The bar beside the view tells it, and the view stays free
TEST_F(MobeatzGapNoticeTest, TheBarOffersAnotherTrainerInALongGap) {
    ASSERT_NO_FATAL_FAILURE(train());
    Shell shell(*app, landscape), upright(*app, portrait);
    EXPECT_EQ("max. 25", shell.text("resistanceButton"));
    loseLong();
    ASSERT_TRUE(QTest::qWaitFor([&] { return shell.text("resistanceButton") == "Geräte" && upright.text("resistanceButton") == "Geräte"; }, 3000));
    trainer->setPaused(true); // the longest sentence
    ASSERT_TRUE(QTest::qWaitFor([&] { return shell.text("resistanceStatus").contains("angehalten"); }, 2000));
    QTest::qWait(300);
    for (Shell *one : {&shell, &upright}) {
        EXPECT_FALSE((*one)["resistanceStatus"]->property("truncated").toBool());
        EXPECT_FALSE((*one)["resistanceLevelMore"]->isEnabled());
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            one->window.grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS")).filePath(one == &shell ? "luecke-leiste-quer.png" : "luecke-leiste-hochkant.png"));
    }
    trainer->setPaused(false);
    upright.item->setProperty("classic", true); // two pages would both tell whether the list is open
    shell.click("resistanceButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "devicesPage"); }, 2000));
    ASSERT_NO_FATAL_FAILURE(findAgain());
    EXPECT_FALSE(shown(shell, "devicesPage"));
    EXPECT_EQ("max. 25", shell.text("resistanceButton"));
}

TEST_F(MobeatzGapNoticeTest, OffersAnotherTrainerInALongGapWithoutTheBar) {
    ASSERT_NO_FATAL_FAILURE(train());
    Shell shell(*app, landscape), upright(*app, portrait);
    for (Shell *one : {&shell, &upright})
        (*one)["resistanceBar"]->setProperty("control", QVariant::fromValue<QObject *>(nullptr)); // as with a trainer that cannot be controlled
    EXPECT_FALSE(shown(shell, "resistanceBar"));
    loseLong();
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "resistanceBar") && shown(upright, "resistanceBar"); }, 3000));
    EXPECT_FALSE(app->live()->paused());
    QTest::qWait(300);
    picture(shell, "luecke-quer");
    picture(upright, "luecke-hochkant");
    trainer->setPaused(true); // after five minutes
    ASSERT_TRUE(QTest::qWaitFor([&] { return shell.text("resistanceStatus").contains("angehalten"); }, 2000));
    QTest::qWait(300);
    picture(shell, "luecke-pause-quer");
    picture(upright, "luecke-pause-hochkant");
    trainer->setPaused(false);

    upright.item->setProperty("classic", true); // two pages would both tell whether the list is open
    shell.click("resistanceButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "devicesPage"); }, 2000));
    ASSERT_NO_FATAL_FAILURE(findAgain());
    EXPECT_FALSE(shown(shell, "resistanceBar"));
    EXPECT_FALSE(shown(shell, "devicesPage"));
    EXPECT_EQ(landscape.width(), box(shell, "pages").width()) << "the view has the whole screen again";
}

// The same for a plan needs homeform, see AGapInTheTrainingWithAPlan in apptests.cpp
TEST_F(MobeatzGapNoticeTest, ThePulseControlGoesOnWithOneTapAfterAGap) {
    ASSERT_NO_FATAL_FAILURE(train());
    Shell shell(*app, landscape);
    PulseControl &control = *app->live()->pulseControl();
    ASSERT_TRUE(QTest::qWaitFor([&] { return control.refusal().isEmpty(); }, 5000)) << qPrintable(control.refusal());
    ASSERT_TRUE(control.start());
    Access::breakConnection(*trainer);
    ASSERT_TRUE(QTest::qWaitFor([&] { return control.interrupted(); }, 2000));
    EXPECT_EQ("Weiter", shell.text("resistanceButton"));
    EXPECT_FALSE(shell["resistanceButton"]->isEnabled());
    EXPECT_FALSE(shell["resistanceLevelMore"]->isEnabled());
    ASSERT_NO_FATAL_FAILURE(findAgain());
    EXPECT_EQ(PulseControl::Paused, control.state());
    ASSERT_TRUE(QTest::qWaitFor([&] { return shell["resistanceButton"]->isEnabled(); }, 3000));
    if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
        shell.window.grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS")).filePath("pulsregelung-weiter-quer.png"));
    shell.click("resistanceButton");
    EXPECT_EQ(PulseControl::Active, control.state());
    control.stop();
}

} // namespace
