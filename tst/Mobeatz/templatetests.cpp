#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "livestate.h"
#include "mobeatzapp.h"
#include "screenshot.h"
#include "shell.h"
#include "statictrainer.h"
#include "trainingfiles.h"

#include <gtest/gtest.h>
#include <memory>

/** An earlier training (Vorlage) that runs along with the current one. */
class MobeatzTemplateTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTemplate")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    QDateTime yesterday = QDateTime::currentDateTime().addDays(-1);
    LiveState live;
    StaticTrainer trainer{150, 120, 60, 7};

    MobeatzTemplateTest() {
        settings.qsettings.clear();
        settings.activate();
        store = std::make_unique<TrainingStore>(folder.path());
    }
    /** The template has 100 W and gets 1 W stronger every 10 seconds. */
    static TrainingSecond rising(int second) { return {100. + second / 10, 100, 60, 6}; }
    QString choose(int seconds, const std::function<TrainingSecond(int)> &second = rising) {
        const QString id = storeTraining(*store, yesterday, seconds, second);
        EXPECT_TRUE(live.templateTraining()->load(store->load(id)));
        return id;
    }
    void trainTo(int second) {
        for (int i = live.seconds() + 1; i <= second; i++) {
            trainer.setSeconds(i);
            live.update(&trainer);
        }
    }
    double value(const char *id) { return live.metric(QLatin1String(id))->value(); }
    QString text(const char *id) { return live.metric(QLatin1String(id))->text(); }
};

TEST_F(MobeatzTemplateTest, WithoutATemplateThereIsNoGap) {
    trainTo(60);
    EXPECT_FALSE(live.templateTraining()->active());
    EXPECT_EQ(QStringLiteral("–"), text("templateGap"));
    EXPECT_EQ(QStringLiteral("–"), text("templateEfficiency"));
}

TEST_F(MobeatzTemplateTest, ShowsHowFarTheTrainingIsAheadAtTheSameSecond) {
    choose(600);
    trainTo(309); // both over the last 10 seconds: 150 W to 130 W
    EXPECT_NEAR(20, value("templateGap"), 0.01);
    EXPECT_EQ(QStringLiteral("+20"), text("templateGap"));
    // Over the last 30 seconds: 150/120 to 129/100
    EXPECT_NEAR((1.25 / 1.29 - 1) * 100, value("templateEfficiency"), 0.01);
    EXPECT_EQ(QStringLiteral("−3,1"), text("templateEfficiency"));
}

TEST_F(MobeatzTemplateTest, APauseMovesNothing) {
    choose(600);
    trainTo(309);
    trainer.setPaused(true);
    for (int i = 0; i < 200; i++) // the clock of the training stands still
        live.update(&trainer);
    EXPECT_NEAR(20, value("templateGap"), 0.01);
    trainer.setPaused(false);
    trainTo(319);
    EXPECT_NEAR(19, value("templateGap"), 0.01);
}

TEST_F(MobeatzTemplateTest, AShorterTemplateLeavesNoGapAfterItsEnd) {
    choose(200);
    trainTo(199);
    EXPECT_TRUE(live.metric(QStringLiteral("templateGap"))->available());
    trainTo(200);
    EXPECT_TRUE(live.templateTraining()->active()); // its line stays
    EXPECT_EQ(QStringLiteral("–"), text("templateGap"));
    EXPECT_EQ(QStringLiteral("–"), text("templateEfficiency"));
    trainTo(400);
    EXPECT_EQ(QStringLiteral("–"), text("templateGap"));
}

TEST_F(MobeatzTemplateTest, ALongerTemplateIsKnownBeyondTheTrainingNow) {
    choose(900);
    trainTo(100);
    const QVariantList points = live.templateTraining()->series(QStringLiteral("power"), 0, 5000, 260);
    ASSERT_FALSE(points.isEmpty());
    EXPECT_EQ(899, points.constLast().toPointF().x());
    EXPECT_NEAR(189, points.constLast().toPointF().y(), 0.5);
    EXPECT_NEAR(189, live.templateTraining()->highest(QStringLiteral("power")), 0.01);
    EXPECT_EQ(900, live.templateTraining()->seconds());
}

TEST_F(MobeatzTemplateTest, ComparesNothingWhereAValueIsMissing) {
    choose(600, [](int second) { // no power for a while and never a pulse
        return TrainingSecond{second >= 100 && second < 200 ? 0. : 120., 0, 60, 6};
    });
    trainTo(150);
    EXPECT_EQ(QStringLiteral("–"), text("templateGap"));
    trainTo(250);
    EXPECT_EQ(QStringLiteral("+30"), text("templateGap"));
    EXPECT_EQ(QStringLiteral("–"), text("templateEfficiency"));
    trainer.online = false;
    live.update(&trainer);
    EXPECT_EQ(QStringLiteral("–"), text("templateGap"));
}

TEST_F(MobeatzTemplateTest, RunsWithItsCorrection) {
    const QString id = storeTraining(*store, yesterday, 300, [](int) { return TrainingSecond{200, 100, 60, 6}; });
    store->set(id, {{"power_factor", 0.5}});
    live.templateTraining()->load(store->load(id));
    trainTo(100);
    EXPECT_EQ(QStringLiteral("+50"), text("templateGap"));
    EXPECT_EQ(QStringLiteral("+25,0"), text("templateEfficiency"));
}

TEST_F(MobeatzTemplateTest, ChosenInTheTrainingItRunsFromTheCurrentSecond) {
    trainTo(309);
    choose(600);
    live.update(&trainer);
    EXPECT_NEAR(20, value("templateGap"), 0.01);
    live.templateTraining()->clear();
    live.update(&trainer);
    EXPECT_EQ(QStringLiteral("–"), text("templateGap"));
}

TEST_F(MobeatzTemplateTest, ANewTrainingStartsTheTemplateAgain) {
    choose(600);
    trainTo(309);
    trainer.setSeconds(0);
    live.update(&trainer);
    trainTo(9);
    EXPECT_EQ(QStringLiteral("+50"), text("templateGap"));
}

/** The choice in the app: from the stored trainings, for one training. */
class MobeatzTemplateChoiceTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTemplateChoice")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    std::unique_ptr<MobeatzApp> app;
    QDateTime yesterday = QDateTime::currentDateTime().addDays(-1);
    TemplateState *chosen = nullptr;
    QString id;

    MobeatzTemplateChoiceTest() {
        settings.qsettings.clear();
        settings.activate();
        store = std::make_unique<TrainingStore>(folder.path());
        app = std::make_unique<MobeatzApp>(&manager);
        app->setTrainings(store.get());
        chosen = app->live()->templateTraining();
        id = storeTraining(*store, yesterday, 300);
    }
    void train() {
        StaticTrainer trainer(150, 120, 60, 7);
        trainer.setSeconds(1);
        app->live()->update(&trainer);
    }
    /** The simulated trainer is connected, the training has not started: the card "Bereit". */
    void connectTrainer() {
        manager.homeformLoaded = true;
        app->startSimulation();
        ASSERT_TRUE(manager.device());
        manager.device()->setPaused(true);
        ASSERT_TRUE(QTest::qWaitFor([this] { return app->live()->connected(); }, 3000));
        ASSERT_FALSE(app->live()->running());
    }
    QString finish(int hoursAgo) { return storeTraining(*store, QDateTime::currentDateTime().addSecs(-3600 * hoursAgo)); }
};

TEST_F(MobeatzTemplateChoiceTest, TheSavedTrainingRefersToItAndTheNextOneHasNone) {
    ASSERT_TRUE(app->chooseTemplate(id));
    EXPECT_EQ(store->info(id).title(), chosen->title());
    train();
    EXPECT_EQ(id, store->info(finish(3)).templateId);
    EXPECT_FALSE(chosen->active());
    train();
    EXPECT_EQ(QString(), store->info(finish(1)).templateId);
}

TEST_F(MobeatzTemplateChoiceTest, ASwitchedOffTemplateLeavesNoReference) {
    app->chooseTemplate(id);
    train();
    EXPECT_TRUE(app->chooseTemplate(QString()));
    EXPECT_FALSE(chosen->active());
    EXPECT_EQ(QString(), store->info(finish(1)).templateId);
}

// Another training that is stored in the meantime, as by the recovery after a crash
TEST_F(MobeatzTemplateChoiceTest, StaysUntilATrainingHasUsedIt) {
    app->chooseTemplate(id);
    EXPECT_EQ(QString(), store->info(finish(1)).templateId);
    EXPECT_EQ(id, chosen->id());
}

TEST_F(MobeatzTemplateChoiceTest, RefusesATrainingWithoutValuesAndAnExcludedOne) {
    const QString excluded = finish(5), broken = finish(3);
    store->set(excluded, {{"excluded", 1}});
    ASSERT_TRUE(QFile::remove(folder.filePath("Trainings/" + broken + ".fit")));
    app->chooseTemplate(id);
    EXPECT_FALSE(app->chooseTemplate(excluded));
    EXPECT_FALSE(app->chooseTemplate(broken));
    EXPECT_FALSE(app->chooseTemplate(QStringLiteral("unknown")));
    EXPECT_EQ(id, chosen->id());
}

TEST_F(MobeatzTemplateChoiceTest, FollowsChangesOfTheStoredTraining) {
    app->chooseTemplate(id);
    train();
    store->set(id, {{"power_factor", 0.5}});
    EXPECT_NEAR(50, chosen->highest(QStringLiteral("power")), 0.01);
    store->edit(id, {{"name", "Bestes"}});
    EXPECT_EQ(QStringLiteral("Bestes"), chosen->title());
    EXPECT_EQ(id, store->info(finish(1)).templateId); // it still ran along

    app->chooseTemplate(id);
    ASSERT_TRUE(store->remove(id, false));
    EXPECT_FALSE(chosen->active());
}

TEST_F(MobeatzTemplateChoiceTest, GoesWithTheHistory) {
    app->chooseTemplate(id);
    app->functions()->select({"elliptical"});
    EXPECT_FALSE(chosen->active());
}

TEST_F(MobeatzTemplateChoiceTest, IsChosenBeforeTheStartAndSwitchedOffAgain) {
    const QString excluded = finish(5);
    store->set(excluded, {{"excluded", 1}});
    connectTrainer();
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        Shell shell(*app, size);
        shell.click("chooseTemplateButton");
        QTest::qWait(50);
        EXPECT_EQ(QStringLiteral("Vorlage wählen"), shell.text("trainingsTitle"));
        EXPECT_FALSE(shell["noTemplateButton"]->isVisible());
        EXPECT_FALSE(shell["comparisonButton"]->isVisible());
        EXPECT_FALSE(shell[qPrintable(QString("training-" + excluded))]); // nothing to compare with
        shell.click(qPrintable("training-" + id));
        QTest::qWait(50);
        EXPECT_EQ(id, chosen->id());
        EXPECT_FALSE(shell["trainingsPage"]);
        EXPECT_TRUE(shell.text("cardDevices").endsWith("\nVorlage: " + chosen->title())) << qPrintable(shell.text("cardDevices"));

        shell.click("chooseTemplateButton");
        QTest::qWait(50);
        shell.click("noTemplateButton");
        QTest::qWait(50);
        EXPECT_FALSE(chosen->active());
        EXPECT_FALSE(shell["trainingsPage"]);
        EXPECT_FALSE(shell.text("cardDevices").contains("Vorlage"));
    }
}

TEST_F(MobeatzTemplateChoiceTest, IsChosenOnThePageOfATraining) {
    Shell shell(*app, QSize(427, 952));
    QMetaObject::invokeMethod(shell.item.data(), "openPage", Q_ARG(QVariant, "TrainingsPage.qml"));
    QTest::qWait(50);
    EXPECT_EQ(QStringLiteral("Trainings"), shell.text("trainingsTitle"));
    shell.click(qPrintable("training-" + id));
    QTest::qWait(50);
    ASSERT_TRUE(shell["trainingPage"]); // the list alone chooses nothing
    EXPECT_FALSE(chosen->active());
    shell.click("templateToggle");
    QTest::qWait(50);
    EXPECT_EQ(id, chosen->id());
    EXPECT_FALSE(shell["trainingPage"]);

    QMetaObject::invokeMethod(shell.item.data(), "openPage", Q_ARG(QVariant, "TrainingsPage.qml"));
    QTest::qWait(50);
    shell.click(qPrintable("training-" + id));
    QTest::qWait(50);
    EXPECT_EQ(QStringLiteral("Vorlage ausschalten"), shell.text("templateToggle"));
    shell.click("templateToggle");
    EXPECT_FALSE(chosen->active());
}

TEST_F(MobeatzTemplateChoiceTest, IsChosenWhileTheTrainingRuns) {
    StaticTrainer trainer(150, 120, 60, 7);
    trainer.setSeconds(100);
    app->live()->update(&trainer);
    Shell shell(*app, QSize(952, 427));
    app->live()->update(&trainer);
    shell.click("moreButton");
    shell.click("templateButton");
    QTest::qWait(50);
    shell.click(qPrintable("training-" + id));
    QTest::qWait(50);
    EXPECT_EQ(id, chosen->id());
    EXPECT_FALSE(shell["trainingsPage"]);
}

TEST_F(MobeatzTemplateChoiceTest, TheComparisonOpensDuringTheTraining) {
    StaticTrainer trainer(150, 120, 60, 7);
    trainer.setSeconds(100);
    app->live()->update(&trainer);
    Shell shell(*app, QSize(427, 952));
    shell.click("moreButton");
    shell.click("comparisonButton");
    QTest::qWait(50);
    ASSERT_TRUE(shell["comparisonPage"]);
    QVariant handled;
    QMetaObject::invokeMethod(shell.item.data(), "goBack", Q_RETURN_ARG(QVariant, handled));
    EXPECT_FALSE(shell["comparisonPage"]);
    EXPECT_TRUE(shell["pauseButton"]->isVisible());
    EXPECT_FALSE(shell["moreMenu"]);
}

TEST_F(MobeatzTemplateChoiceTest, ShowsTheTrainingWhoseFileIsMissing) {
    ASSERT_TRUE(QFile::remove(folder.filePath("Trainings/" + id + ".fit")));
    connectTrainer();
    Shell shell(*app, QSize(427, 952));
    shell.click("chooseTemplateButton");
    QTest::qWait(50);
    shell.click(qPrintable("training-" + id));
    QTest::qWait(50);
    EXPECT_FALSE(chosen->active());
    ASSERT_TRUE(shell["fileMissing"]);
    EXPECT_TRUE(shell["fileMissing"]->isVisible());
    EXPECT_FALSE(shell["templateToggle"]->isVisible());
}

TEST_F(MobeatzTemplateChoiceTest, IsNotOfferedWithoutTheHistory) {
    connectTrainer();
    {
        Shell shell(*app, QSize(427, 952));
        ASSERT_TRUE(shell["chooseTemplateButton"]->isVisible());
    }
    app->functions()->select({"elliptical"});
    Shell shell(*app, QSize(427, 952));
    EXPECT_FALSE(shell["chooseTemplateButton"]->isVisible());
}

TEST_F(MobeatzTemplateChoiceTest, Screenshots) {
    store->edit(id, {{"name", "Intervalle im Garten"}, {"kind", "intervall"}});
    finish(50);
    finish(75);
    app->chooseTemplate(id);
    connectTrainer();
    const QUrl url(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml"));
    const QVariantMap properties{{QStringLiteral("app"), QVariant::fromValue(app.get())}};
    EXPECT_TRUE(Screenshot().save(url, QStringLiteral("vorlage-start"), properties));
    const auto withLayer = [&](const char *page, const char *name, const QVariantMap &more) {
        QVariantMap all{{QStringLiteral("trainings"), QVariant::fromValue(store.get())}};
        for (auto one = more.cbegin(); one != more.cend(); ++one)
            all.insert(one.key(), one.value());
        EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/") + QLatin1String(page)), QLatin1String(name), all));
    };
    withLayer("TrainingsPage.qml", "vorlage-auswahl", {{QStringLiteral("choosing"), true}, {QStringLiteral("templateId"), id}});
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/TrainingPage.qml")), QStringLiteral("vorlage-training"),
                                  {{QStringLiteral("training"), store->details(id)}, {QStringLiteral("templates"), true}}));
}
