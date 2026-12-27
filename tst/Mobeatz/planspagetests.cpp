#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "devices/horizontreadmill/horizontreadmill.h"
#include "mobeatzapp.h"
#include "page.h"
#include "screenshot.h"
#include "shell.h"

#include <QDir>
#include <QStandardPaths>

namespace {

/** Without homeform, so no plan runs here. That way is tested in apptests.cpp. */
class MobeatzPlansPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPlansPage")};
    QScopedPointer<bluetooth> manager;
    QScopedPointer<MobeatzApp> app;
    QScopedPointer<trainprogram> program;

    MobeatzPlansPageTest() {
        QStandardPaths::setTestModeEnabled(true);
        QDir(PlanStore::defaultFolder()).removeRecursively();
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        manager.reset(new bluetooth(false, QString(), true, true, 200, true, false, 4, 1.0, false));
        manager->homeformLoaded = true;
        app.reset(new MobeatzApp(manager.data()));
        app->live()->plan()->connectTo(app->resistance(), [this](const QList<trainrow> &rows, const QString &) {
            program.reset(new trainprogram(rows, manager.data()));
            return program.data();
        });
    }
    ~MobeatzPlansPageTest() override {
        ResistanceControl::instance()->allow(ResistanceControl::Nobody);
        ResistanceControl::instance()->update(nullptr, 0);
        QDir(PlanStore::defaultFolder()).removeRecursively();
        QStandardPaths::setTestModeEnabled(false);
    }
    static void open(Shell &shell) {
        shell.click("menuButton");
        shell.click("menu_targets");
        QTest::qWait(50);
        ASSERT_TRUE(shell["plansPage"]);
    }
    static void scrollToEnd(Shell &shell) {
        QTest::qWait(50);
        QQuickItem *flick = shell["plansFlick"];
        flick->setProperty("contentY", qMax(0.0, flick->property("contentHeight").toDouble() - flick->height()));
    }
};

TEST_F(MobeatzPlansPageTest, ChoosesAPlanAndDropsIt) {
    Shell shell(*app, portrait);
    open(shell);
    shell.click("load_grundlage");
    EXPECT_EQ(QStringLiteral("grundlage"), app->live()->plan()->id());
    EXPECT_TRUE(app->live()->plan()->active());
    EXPECT_EQ(QStringLiteral("Grundlage beginnt mit dem Training."), shell.text("loadedText"));
    shell.click("abortButton");
    EXPECT_FALSE(app->live()->plan()->active());
}

TEST_F(MobeatzPlansPageTest, SwitchingThePlansOffEndsTheLoadedOne) {
    ASSERT_TRUE(app->loadPlan(QStringLiteral("locker")));
    app->functions()->select({QStringLiteral("elliptical"), QStringLiteral("history")});
    EXPECT_TRUE(QTest::qWaitFor([&] { return !app->live()->plan()->active(); }, 1000));
    Shell shell(*app, portrait);
    shell.click("menuButton");
    EXPECT_FALSE(shell["menu_targets"]->isVisible());
}

TEST_F(MobeatzPlansPageTest, ThePermissionIsOffAndNeedsATrainerThatCanBeControlled) {
    Shell shell(*app, portrait);
    open(shell);
    shell.click("load_intervall-5x2");
    EXPECT_FALSE(shell["allowRow"]->property("checked").toBool());
    EXPECT_FALSE(shell["allowRow"]->isEnabled());

    settings.qsettings.setValue(QZSettings::fakedevice_elliptical, true);
    settings.qsettings.sync();
    manager->deviceDiscovered(QBluetoothDeviceInfo());
    app->resistance()->update(manager->device(), 0);
    EXPECT_TRUE(shell["allowRow"]->isEnabled());
    EXPECT_EQ(ResistanceControl::Nobody, app->resistance()->owner());
    // Without waiting: there is no homeform here, so the app takes the permission back with its next look at the program
    QMetaObject::invokeMethod(shell["allowRow"], "clicked");
    EXPECT_EQ(ResistanceControl::Plan, app->resistance()->owner());
    EXPECT_TRUE(shell["allowRow"]->property("checked").toBool());
    QMetaObject::invokeMethod(shell["allowRow"], "clicked");
    EXPECT_EQ(ResistanceControl::Nobody, app->resistance()->owner());
}

TEST_F(MobeatzPlansPageTest, PointsToTheDriverWhenTheTrainerRunsAsATreadmill) {
    Shell shell(*app, portrait);
    open(shell);
    shell.click("load_grundlage");
    horizontreadmill treadmill(false, false);
    treadmill.rawRecorder.setReplaying(); // counts as connected
    treadmill.setPaused(true);            // the pages close when a training runs
    app->live()->update(&treadmill);
    app->resistance()->update(&treadmill, 0);
    EXPECT_FALSE(shell["allowRow"]->isEnabled());
    const QString note = shell["allowRow"]->property("note").toString();
    EXPECT_TRUE(note.contains(QStringLiteral("Geräteart"))) << qPrintable(note);
    app->resistance()->update(nullptr, 0);
}

TEST_F(MobeatzPlansPageTest, BuildsAPlanWithARepeatedGroup) {
    Shell shell(*app, portrait);
    open(shell);
    scrollToEnd(shell);
    shell.click("newButton");
    ASSERT_TRUE(shell["planEditor"]);
    shell.type("nameField", QStringLiteral("Treppe"));
    shell.click("kind0_0_resistance");
    shell.click("value0_0More");
    shell.click("times0More");
    shell.click("times0More");
    shell.click("addSection0");
    shell.click("kind0_1_cadence");
    shell.click("seconds0_1Less");
    QMetaObject::invokeMethod(shell["planEditor"], "closeRequested");
    QTest::qWait(50);
    EXPECT_FALSE(shell["planEditor"]);

    ASSERT_EQ(4, app->plans()->plans().size());
    const TrainingPlan plan = app->plans()->plan(app->plans()->plans().last().toMap()[QStringLiteral("id")].toString());
    EXPECT_EQ(QStringLiteral("Treppe"), plan.name);
    ASSERT_EQ(1, plan.groups.size());
    EXPECT_EQ(3, plan.groups.first().times);
    EXPECT_EQ((QVector<PlanSection>{{300, PlanSection::Resistance, 9}, {285, PlanSection::Cadence, 65}}), plan.groups.first().sections);
}

TEST_F(MobeatzPlansPageTest, SaysWhatIsMissingAndAsksBeforeLosingChanges) {
    Shell shell(*app, portrait);
    open(shell);
    shell.click("edit_locker"); // a copy
    EXPECT_EQ(QStringLiteral("Locker (Kopie)"), shell.text("nameField"));
    shell.type("nameField", QString());
    QMetaObject::invokeMethod(shell["planEditor"], "closeRequested");
    ASSERT_TRUE(shell["planEditor"]);
    EXPECT_EQ(QStringLiteral("Die Vorgabe braucht einen Namen."), shell.text("editorError"));

    shell.click("seconds0_0More");
    QVariant handled;
    QMetaObject::invokeMethod(shell.item.data(), "goBack", Q_RETURN_ARG(QVariant, handled));
    QTest::qWait(50);
    ASSERT_TRUE(shell["question"]);
    ASSERT_TRUE(shell["planEditor"]);
    shell.click("answerCancel");
    ASSERT_TRUE(shell["planEditor"]);
    QMetaObject::invokeMethod(shell["discardButton"], "clicked"); // asks too
    shell.click("answer1");
    QTest::qWait(50);
    EXPECT_FALSE(shell["planEditor"]);
    EXPECT_TRUE(shell["plansPage"]);
    EXPECT_EQ(3, app->plans()->plans().size());
}

TEST_F(MobeatzPlansPageTest, DeletesAnOwnPlanAfterAQuestion) {
    ASSERT_EQ(QString(), app->plans()->save(QString(), QStringLiteral("Eigene"), app->plans()->plan(QStringLiteral("locker")).toVariant()));
    const QByteArray id = app->plans()->plans().last().toMap()[QStringLiteral("id")].toString().toUtf8();
    Shell shell(*app, portrait);
    open(shell);
    EXPECT_FALSE(shell["delete_locker"]->isVisible());
    scrollToEnd(shell);
    shell.click(("delete_" + id).constData());
    ASSERT_TRUE(shell["question"]);
    shell.click("answerCancel");
    QTest::qWait(50);
    EXPECT_FALSE(shell["question"]);
    EXPECT_EQ(4, app->plans()->plans().size());
    shell.click(("delete_" + id).constData());
    shell.click("answer1");
    EXPECT_EQ(3, app->plans()->plans().size());
}

TEST_F(MobeatzPlansPageTest, Screenshots) {
    app->plans()->save(QString(), QStringLiteral("Treppe"),
                       {QVariantMap{{QStringLiteral("times"), 3},
                                    {QStringLiteral("sections"),
                                     app->plans()->plan(QStringLiteral("intervall-5x2")).toVariant().at(1).toMap()[QStringLiteral("sections")]}}});
    settings.qsettings.setValue(QZSettings::fakedevice_elliptical, true);
    settings.qsettings.sync();
    manager->deviceDiscovered(QBluetoothDeviceInfo());
    app->resistance()->update(manager->device(), 0);
    app->live()->update(manager->device());
    app->loadPlan(QStringLiteral("intervall-5x2"));
    const QVariantMap properties{{QStringLiteral("app"), QVariant::fromValue(app.data())}};
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/PlansPage.qml")), QStringLiteral("vorgaben"), properties));
    EXPECT_TRUE(Screenshot().save(
        QUrl(QStringLiteral("qrc:/mobeatz/qml/PlanEditor.qml")), QStringLiteral("vorgabe-aendern"),
        {{QStringLiteral("plans"), QVariant::fromValue(app->plans())},
         {QStringLiteral("name"), QStringLiteral("5 × 2 Minuten Intervall")},
         {QStringLiteral("groups"), app->plans()->plan(QStringLiteral("intervall-5x2")).toVariant()}}));
}

} // namespace
