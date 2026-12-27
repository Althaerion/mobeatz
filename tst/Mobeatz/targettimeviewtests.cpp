#include "evaluationstate.h"
#include "mobeatzapp.h"
#include "plantraining.h"
#include "shell.h"
#include "trainingfiles.h"
#include "viewchecks.h"

#include <memory>

namespace {

const char *const views[] = {"landscape", "orbit", "ladder", "poster", "core", "mountains", "map", "cycling", "comic", "horizont"};

/** The chosen duration (Zielzeit) in the views and its card. */
class MobeatzTargetTimeViewTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTargetTimeView")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    std::unique_ptr<MobeatzApp> app;
    LiveState *live = nullptr;
    TargetTime *target = nullptr;

    MobeatzTargetTimeViewTest() {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
        settings.activate();
        store = std::make_unique<TrainingStore>(folder.path());
        app = std::make_unique<MobeatzApp>(&manager);
        app->setTrainings(store.get());
        live = app->live();
        target = live->targetTime();
    }
    void connectTrainer() {
        manager.homeformLoaded = true;
        app->startSimulation();
        ASSERT_TRUE(manager.device());
        manager.device()->setPaused(true);
        ASSERT_TRUE(QTest::qWaitFor([this] { return live->connected(); }, 3000));
    }
    /** The simulated trainer runs and has this second. */
    void train(int seconds) {
        connectTrainer();
        manager.device()->setPaused(false);
        fakeelliptical *trainer = dynamic_cast<fakeelliptical *>(manager.device());
        ASSERT_TRUE(trainer);
        for (int i = 0; i < seconds; i++) {
            trainer->advance(1);
            live->update(trainer);
        }
        ASSERT_TRUE(live->running());
    }
    static bool shows(Shell &shell, const char *name) {
        return QTest::qWaitFor([&] { return shell[name] && shell[name]->isVisible(); }, 2000);
    }
    static bool gone(Shell &shell, const char *name) {
        return QTest::qWaitFor([&] { return !shell[name] || !shell[name]->isVisible(); }, 2000);
    }
    void showView(const char *id) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(id));
        settings.qsettings.sync();
    }
};

TEST_F(MobeatzTargetTimeViewTest, IsChosenBeforeTheStartWithTheLastOneSuggested) {
    connectTrainer();
    for (const QSize &size : {landscape, portrait}) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/target_time"), 25);
        Shell shell(*app, size);
        EXPECT_FALSE(shell.text("cardDevices").contains("Zielzeit"));
        shell.click("targetTimeButton");
        ASSERT_TRUE(shows(shell, "targetTimeCard"));
        EXPECT_EQ("25 min wie zuletzt", shell.text("targetTimeLast"));
        shell.click("targetTimeLast");
        EXPECT_TRUE(gone(shell, "targetTimeCard"));
        EXPECT_EQ(25, target->minutes());
        EXPECT_TRUE(shell.text("cardDevices").endsWith("\nZielzeit: 25 min")) << qPrintable(shell.text("cardDevices"));

        shell.click("targetTimeButton");
        ASSERT_TRUE(shows(shell, "targetTimeCard"));
        shell.click("targetTimeRemove");
        EXPECT_TRUE(gone(shell, "targetTimeCard"));
        EXPECT_EQ(0, target->minutes());
    }
}

TEST_F(MobeatzTargetTimeViewTest, TwoTapsChooseItInTheRunningTraining) {
    train(1000);
    Shell shell(*app, landscape);
    ASSERT_FALSE(shell["targetTimeButton"]->isVisible());
    shell.click("fieldTime");
    ASSERT_TRUE(shows(shell, "targetTimeCard"));
    EXPECT_FALSE(shell["targetTime15"]->isEnabled()) << "already over";
    EXPECT_TRUE(shell["targetTime20"]->isEnabled());
    EXPECT_FALSE(shell["targetTimeRemove"]->isVisible());
    shell.click("targetTime45");
    EXPECT_TRUE(gone(shell, "targetTimeCard"));
    EXPECT_EQ(45, target->minutes());

    shell.click("fieldTime"); // change it
    ASSERT_TRUE(shows(shell, "targetTimeCard"));
    EXPECT_TRUE(shell["targetTime45"]->property("selected").toBool());
    EXPECT_FALSE(shell["targetTimeLast"]->isVisible()) << "it is the current one";
    QMetaObject::invokeMethod(shell.item.data(), "goBack");
    EXPECT_TRUE(gone(shell, "targetTimeCard"));
    EXPECT_EQ(45, target->minutes());
}

TEST_F(MobeatzTargetTimeViewTest, TakesAnyOtherDuration) {
    train(700);
    Shell shell(*app, portrait);
    shell.click("fieldTime");
    ASSERT_TRUE(shows(shell, "targetTimeCard"));
    for (const char *wrong : {"", "11", "601"}) {
        shell.type("targetTimeOther", QLatin1String(wrong));
        shell.click("targetTimeAccept");
        EXPECT_EQ("Bitte gib 12 bis 600 Minuten ein.", shell.text("targetTimeError")) << wrong;
    }
    EXPECT_EQ(0, target->minutes());
    shell.type("targetTimeOther", "12");
    shell.click("targetTimeAccept");
    EXPECT_TRUE(gone(shell, "targetTimeCard"));
    EXPECT_EQ(12, target->minutes());
}

TEST_F(MobeatzTargetTimeViewTest, EveryViewShowsTheProgressAndKeepsItsPartsApart) {
    EvaluationState evaluation;
    for (const char *id : views) {
        showView(id);
        for (const auto &[size, extra] : {std::pair(landscape, false), {portrait, false}, {landscape, true}, {portrait, true},
                                          {QSize(788, 427), true}, {QSize(427, 840), true}}) {
            switchExtraFields(settings.qsettings, extra);
            LiveState state;
            StaticTrainer trainer(150, 140, 60, 7);
            trainer.setProperty(LiveState::simulatedProperty, true); // the badge, as in the other checks of the views
            state.update(&trainer);
            state.targetTime()->choose(20);
            trainer.setSeconds(300);
            state.update(&trainer);
            Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(&state)},
                                        {QStringLiteral("evaluation"), QVariant::fromValue(&evaluation)},
                                        {QStringLiteral("templates"), true}}, size);
            QTest::qWait(50);
            QQuickItem *time = page["fieldTime"];
            ASSERT_TRUE(time) << id;
            EXPECT_EQ(QStringLiteral("5:00"), page.text("fieldTime")) << id;
            EXPECT_EQ(QStringLiteral("noch 15:00"), textOf(time, "label")) << id;
            QQuickItem *bar = findItem(time, QStringLiteral("targetProgress"));
            ASSERT_TRUE(bar && bar->isVisible()) << id;
            EXPECT_NEAR(0.25, bar->width() / bar->parentItem()->width(), 0.01) << id;

            QVector<const char *> names{"fieldTime", "controls", "field0", "field1", "field2"};
            if (qstrcmp(id, "cycling") != 0) // has no fourth one
                names.append(qstrcmp(id, "landscape") == 0 ? "fieldMain" : "field3");
            for (const char *name : names) {
                ASSERT_TRUE(page[name]) << id << " " << name;
                EXPECT_TRUE(QRectF(QPointF(0, 0), size).contains(boxOf(page[name]))) << id << " " << name << " " << size.width();
                if (page[name] != time)
                    EXPECT_FALSE(boxOf(time).intersects(boxOf(page[name]))) << id << " " << name << " " << size.width();
            }

            trainer.setSeconds(1300);
            state.update(&trainer);
            EXPECT_EQ(QStringLiteral("21:40"), page.text("fieldTime")) << id;
            EXPECT_EQ(QStringLiteral("20 min geschafft"), textOf(time, "label")) << id;
            EXPECT_FALSE(findItem(time, QStringLiteral("label"))->property("truncated").toBool()) << id;
        }
    }
}

TEST_F(MobeatzTargetTimeViewTest, WithoutItNothingChanges) {
    train(100);
    Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(live)}}, landscape);
    QQuickItem *time = page["fieldTime"];
    const qreal height = time->height();
    EXPECT_FALSE(findItem(time, QStringLiteral("label"))->isVisible());
    EXPECT_FALSE(findItem(time, QStringLiteral("targetProgress")) && findItem(time, QStringLiteral("targetProgress"))->isVisible());
    target->choose(30);
    EXPECT_GT(time->height(), height);
    target->remove();
    EXPECT_EQ(height, time->height());
}

// Wherever the person has put the time of the training
TEST_F(MobeatzTargetTimeViewTest, GoesAlongWhenTheTimeIsInAnotherField) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/fields/landscape/landscape"), QStringLiteral("{\"time\":\"cadence\",\"bottom1\":\"elapsed\"}"));
    settings.qsettings.sync();
    train(300);
    target->choose(15);
    Shell shell(*app, landscape);
    EXPECT_TRUE(textOf(shell["field0"], "label").startsWith("noch "));
    shell.click("fieldTime");
    QTest::qWait(100);
    EXPECT_FALSE(shell["targetTimeCard"]);
    shell.click("field0");
    EXPECT_TRUE(shows(shell, "targetTimeCard"));
}

TEST_F(MobeatzTargetTimeViewTest, IsNotOfferedWithAPlan) {
    connectTrainer();
    std::unique_ptr<trainprogram> program;
    live->plan()->connectTo(app->resistance(), [&](const QList<trainrow> &rows, const QString &) {
        program = std::make_unique<trainprogram>(rows, &manager);
        return program.get();
    });
    target->choose(30);
    Shell shell(*app, landscape);
    shell.click("targetTimeButton");
    ASSERT_TRUE(shows(shell, "targetTimeCard"));
    TrainingPlan plan;
    plan.id = plan.name = QStringLiteral("Test");
    plan.groups = {{1, {section(600, PlanSection::Zone, 2)}}};
    ASSERT_TRUE(live->plan()->load(plan));
    EXPECT_EQ(0, target->minutes());
    EXPECT_TRUE(gone(shell, "targetTimeCard"));
    EXPECT_FALSE(shell["targetTimeButton"]->isVisible());
    manager.device()->setPaused(false);
    ASSERT_TRUE(QTest::qWaitFor([&] { return live->running(); }, 2000));
    shell.click("fieldTime");
    QTest::qWait(100);
    EXPECT_FALSE(shell["targetTimeCard"]);
    live->plan()->abort(); // it is offered again, but nobody has asked now
    QTest::qWait(100);
    EXPECT_FALSE(shell["targetTimeCard"]);
    shell.click("fieldTime");
    EXPECT_TRUE(shows(shell, "targetTimeCard"));
}

TEST_F(MobeatzTargetTimeViewTest, DoesNotComeOverTheSummaryAfterAPlan) {
    train(100);
    std::unique_ptr<trainprogram> program;
    live->plan()->connectTo(app->resistance(), [&](const QList<trainrow> &rows, const QString &) {
        program = std::make_unique<trainprogram>(rows, &manager);
        return program.get();
    });
    TrainingPlan plan;
    plan.id = plan.name = QStringLiteral("Test");
    plan.groups = {{1, {section(600, PlanSection::Zone, 2)}}};
    ASSERT_TRUE(live->plan()->load(plan));
    Shell shell(*app, landscape);
    shell.click("fieldTime");
    storeTraining(*store, QDateTime::currentDateTime());
    manager.device()->setPaused(true);
    program.reset(); // as homeform, the plan ends with the training
    live->plan()->abort();
    ASSERT_TRUE(shows(shell, "summaryPage"));
    QTest::qWait(300);
    EXPECT_FALSE(shell["targetTimeCard"]);
}

TEST_F(MobeatzTargetTimeViewTest, TheCardClosesWithoutABindingLoop) {
    connectTrainer();
    std::unique_ptr<trainprogram> program;
    live->plan()->connectTo(app->resistance(), [&](const QList<trainrow> &rows, const QString &) {
        program = std::make_unique<trainprogram>(rows, &manager);
        return program.get();
    });
    Shell shell(*app, landscape);
    QStringList warnings;
    QObject::connect(&shell.engine, &QQmlEngine::warnings, [&](const QList<QQmlError> &all) {
        for (const QQmlError &one : all)
            warnings.append(one.toString());
    });
    shell.click("targetTimeButton");
    ASSERT_TRUE(shows(shell, "targetTimeCard"));
    TrainingPlan plan;
    plan.id = plan.name = QStringLiteral("Test");
    plan.groups = {{1, {section(600, PlanSection::Zone, 2)}}};
    ASSERT_TRUE(live->plan()->load(plan));
    EXPECT_TRUE(gone(shell, "targetTimeCard"));
    EXPECT_EQ("", warnings.join('\n').toStdString());
    live->plan()->abort();
}

TEST_F(MobeatzTargetTimeViewTest, EndsWithTheStoredTraining) {
    train(100);
    target->choose(30);
    storeTraining(*store, QDateTime::currentDateTime());
    EXPECT_EQ(0, target->minutes());
    EXPECT_EQ(0, target->elapsed());
}

TEST_F(MobeatzTargetTimeViewTest, Screenshots) {
    connectTrainer();
    const QUrl url(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml"));
    const QVariantMap properties{{QStringLiteral("app"), QVariant::fromValue(app.get())}};
    target->choose(45);
    EXPECT_TRUE(Screenshot().save(url, QStringLiteral("zielzeit-start"), properties));
    QVariantMap open = properties;
    open[QStringLiteral("targetTimeOpen")] = true;
    target->remove();
    EXPECT_TRUE(Screenshot().save(url, QStringLiteral("zielzeit-auswahl"), open));
    train(1000);
    target->choose(30);
    EXPECT_TRUE(Screenshot().save(url, QStringLiteral("zielzeit-aendern"), open));
    for (const char *id : views) {
        showView(id);
        EXPECT_TRUE(Screenshot().save(url, QStringLiteral("zielzeit-") + QLatin1String(id), properties));
    }
    showView("landscape");
    target->choose(17);
    for (int i = 0; i < 60; i++) {
        dynamic_cast<fakeelliptical *>(manager.device())->advance(1);
        live->update(manager.device());
    }
    EXPECT_TRUE(Screenshot().save(url, QStringLiteral("zielzeit-geschafft"), properties));
}

} // namespace
