#include "devices/treadmill.h"
#include "mobeatzapp.h"
#include "plantraining.h"
#include "replay.h"
#include "screenshot.h"
#include "shell.h"
#include "trainingfiles.h"

#include <cmath>
#include <memory>

namespace {

const double missing = std::nan("");

/** A course of levels: {seconds, level} one after the other. */
QVector<double> course(const QVector<QPair<int, double>> &stretches) {
    QVector<double> all;
    for (const auto &stretch : stretches)
        all += QVector<double>(stretch.first, stretch.second);
    return all;
}

/** "300x6 120x14" */
std::string text(const QVector<PlanSection> &sections) {
    QStringList parts;
    for (const PlanSection &section : sections)
        parts << QString("%1x%2").arg(section.seconds).arg(section.value);
    return parts.join(' ').toStdString();
}
std::string sectionsOf(const QVector<QPair<int, double>> &stretches) { return text(Replay::sections(course(stretches))); }

} // namespace

TEST(MobeatzReplaySectionsTest, EveryLevelThatWasHeldIsASection) {
    EXPECT_EQ("300x6 120x14 30x7 30x14 300x5", sectionsOf({{300, 6}, {120, 14}, {30, 7}, {30, 14}, {300, 5}}));
    EXPECT_EQ(PlanSection::Resistance, Replay::sections(course({{60, 6}})).constFirst().kind);
}

TEST(MobeatzReplaySectionsTest, AShortChangeAndBackDisappears) {
    EXPECT_EQ("304x6", sectionsOf({{100, 6}, {4, 9}, {200, 6}}));
    // Again and again, as from a trainer whose report flickers
    QVector<QPair<int, double>> flicker;
    for (int i = 0; i < 100; i++)
        flicker << qMakePair(4, 6.) << qMakePair(2, 7.);
    EXPECT_EQ("600x6", sectionsOf(flicker));
}

TEST(MobeatzReplaySectionsTest, TheLevelsOnTheWayToAnotherOneBelongToTheirNeighbours) {
    const QVector<PlanSection> sections =
        Replay::sections(course({{120, 6}, {1, 7}, {1, 8}, {1, 9}, {1, 10}, {1, 11}, {1, 12}, {1, 13}, {120, 14}}));
    ASSERT_EQ(2, sections.size()) << text(sections);
    EXPECT_EQ(6, sections.at(0).value);
    EXPECT_EQ(14, sections.at(1).value);
    EXPECT_NEAR(123, sections.at(0).seconds, 4);
    EXPECT_EQ(247, sections.at(0).seconds + sections.at(1).seconds);
}

TEST(MobeatzReplaySectionsTest, ASlowRiseBecomesStepsThatAreLongEnough) {
    QVector<QPair<int, double>> rise;
    for (int level = 1; level <= 30; level++)
        rise << qMakePair(7, double(level));
    const QVector<PlanSection> sections = Replay::sections(course(rise));
    EXPECT_GE(sections.size(), 5) << text(sections);
    int seconds = 0, before = 0;
    for (const PlanSection &section : sections) {
        EXPECT_GE(section.seconds, Replay::shortestSection) << text(sections);
        EXPECT_GT(section.value, before) << text(sections);
        before = section.value;
        seconds += section.seconds;
    }
    EXPECT_EQ(210, seconds);
}

TEST(MobeatzReplaySectionsTest, ASecondWithoutALevelKeepsTheOneBefore) {
    EXPECT_EQ("60x6 60x8", sectionsOf({{10, missing}, {20, 6}, {30, missing}, {40, 8}, {20, missing}}));
    EXPECT_EQ("", sectionsOf({{600, missing}}));
}

TEST(MobeatzReplaySectionsTest, AVeryShortTrainingIsOneSection) { EXPECT_EQ("9x6", sectionsOf({{6, 6}, {3, 8}})); }

namespace {

/** The course the simulated person trains by itself: 30 minutes. */
const QVector<QPair<int, double>> intervals{{300, 6}, {120, 14}, {120, 7}, {120, 14}, {120, 7}, {120, 14}, {120, 7},
                                            {120, 14}, {120, 7}, {120, 14}, {120, 7}, {300, 5}};

Training trainingWith(const QVector<double> &resistance) {
    Training training;
    training.info.id = QStringLiteral("20261220T100000Z");
    training.info.start = QDateTime::currentDateTime().addDays(-2);
    training.info.seconds = resistance.size();
    training.resistance = resistance;
    training.power = training.heart = training.cadence = QVector<double>(resistance.size(), 100);
    return training;
}

} // namespace

TEST(MobeatzReplayPlanTest, RefusesWhatCannotBeTrainedAgainAndSaysWhy) {
    EXPECT_EQ(QString(), Replay::refusal(trainingWith(course({{600, 8}}))));
    EXPECT_TRUE(Replay::refusal(Training()).contains("Trainingsdatei"));
    EXPECT_TRUE(Replay::refusal(trainingWith(course({{600, missing}}))).contains("keinen Widerstand"));
    EXPECT_TRUE(Replay::refusal(trainingWith(course({{400, missing}, {200, 8}}))).contains("weniger als der Hälfte"));
    EXPECT_EQ(QString(), Replay::refusal(trainingWith(course({{200, missing}, {400, 8}}))));

    Training treadmill = trainingWith(course({{600, 8}}));
    treadmill.info.device = QStringLiteral("laufband");
    EXPECT_TRUE(Replay::refusal(treadmill).contains("Laufband"));
    Training excluded = trainingWith(course({{600, 8}}));
    excluded.info.excluded = true;
    EXPECT_TRUE(Replay::refusal(excluded).contains("ausgeschlossen"));
}

/** The simulated trainer with a stored training as Vorgabe and Vorlage. */
class MobeatzReplayRunTest : public PlanTraining {};

// The first training runs by the program of the simulation. The second one follows only the levels of the first
TEST_F(MobeatzReplayRunTest, HasTheSameLevelsAndNoGapToTheTemplate) {
    fakeelliptical before(false, false, true);
    Training first;
    first.info.id = QStringLiteral("20261220T100000Z");
    before.clearStats();
    for (int i = 0; i < 1800; i++) {
        before.advance(1);
        first.resistance << before.currentResistance().value();
        first.power << before.wattsMetric().value();
        first.heart << before.currentHeart().value();
        first.cadence << before.currentCadence().value();
    }
    const TrainingPlan again = Replay::plan(first);
    EXPECT_EQ(::text(Replay::sections(course(intervals))), ::text(again.sections()));
    ASSERT_TRUE(plan.load(again));
    ASSERT_TRUE(live.templateTraining()->load(first));
    begin();
    control.allow(ResistanceControl::Plan);

    int others = 0, sameSince = 0;
    double widest = 0, widestSettled = 0;
    for (int second = 0; second < 1790; second++) {
        run(1);
        const bool same = qRound(trainer->currentResistance().value()) == qRound(first.resistance.at(second));
        others += !same;
        sameSince = same ? sameSince + 1 : 0;
        const double gap = live.metric(QStringLiteral("templateGap"))->value();
        ASSERT_FALSE(std::isnan(gap)) << second;
        widest = qMax(widest, qAbs(gap));
        if (sameSince > 40)
            widestSettled = qMax(widestSettled, qAbs(gap));
    }
    EXPECT_EQ(QList<int>({6, 14, 7, 14, 7, 14, 7, 14, 7, 14, 7, 5}), levels());
    // The command goes out when the section has begun. 1 s late at each of the 11 changes: a step of 120 W is then a
    // gap of about 12 W in the mean over 10 s, for a moment
    EXPECT_LE(others, 11);
    EXPECT_LT(widest, 20);
    EXPECT_LT(widestSettled, 3); // the person of the simulation sways, and the live second 1 is the stored second 0
}

TEST_F(MobeatzReplayRunTest, WithoutThePermissionItOnlyShowsTheTarget) {
    ASSERT_TRUE(plan.load(Replay::plan(trainingWith(course({{60, 9}, {60, 12}})))));
    begin();
    run(50);
    EXPECT_EQ(QList<int>(), levels());
    EXPECT_EQ(QStringLiteral("Stufe 9"), plan.target());
    EXPECT_EQ(QStringLiteral("Stufe 12"), plan.nextTarget());
    EXPECT_EQ(QStringLiteral("Bitte selbst einstellen"), plan.resistanceText());
}

/** Has only 10 levels. */
class SmallTrainer : public fakeelliptical {
  public:
    SmallTrainer() : fakeelliptical(false, false, true) {}
    resistance_t maxResistance() override { return 10; }
};

TEST_F(MobeatzReplayRunTest, ShowsNoLevelTheTrainerDoesNotHave) {
    ASSERT_TRUE(plan.load(Replay::plan(trainingWith(course({{60, 9}, {60, 14}})))));
    EXPECT_EQ(QStringLiteral("Stufe 14"), plan.nextTarget()); // no trainer yet
    SmallTrainer small;
    control.update(&small, now);
    live.update(&small);
    EXPECT_EQ(QStringLiteral("Stufe 10"), plan.nextTarget());
    EXPECT_EQ(10, plan.sections().at(1).toMap()["value"].toInt());
    // It is known from the start for the next one
    ASSERT_TRUE(plan.load(Replay::plan(trainingWith(course({{60, 14}, {60, 9}})))));
    EXPECT_EQ(QStringLiteral("Stufe 10"), plan.target());
}

class Treadmill : public treadmill {
  public:
    bool connected() override { return true; }
};

/** In the app: chosen, taken away and stored together. */
class MobeatzReplayTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzReplay")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    std::unique_ptr<trainprogram> program;
    std::unique_ptr<MobeatzApp> app;
    fakeelliptical trainer{false, false, true};
    Replay *replay = nullptr;
    PlanState *plan = nullptr;
    TemplateState *shown = nullptr;
    QString id;

    MobeatzReplayTest() {
        settings.qsettings.clear();
        settings.activate();
        store = std::make_unique<TrainingStore>(folder.path());
        app = std::make_unique<MobeatzApp>(&manager);
        app->setTrainings(store.get());
        // Without homeform, which has the program in the app
        app->live()->plan()->connectTo(app->resistance(), [this](const QList<trainrow> &rows, const QString &) {
            program.reset(new trainprogram(rows, &manager));
            return program.get();
        });
        replay = app->replay();
        plan = app->live()->plan();
        shown = app->live()->templateTraining();
        id = storeLevels(-1, {{60, 6}, {60, 14}});
    }
    ~MobeatzReplayTest() { ResistanceControl::instance()->allow(ResistanceControl::Nobody); }

    QString storeLevels(int days, const QVector<QPair<int, double>> &stretches) {
        const QVector<double> levels = course(stretches);
        return storeTraining(*store, QDateTime::currentDateTime().addDays(days), levels.size(),
                             [&](int second) { return TrainingSecond{100, 120, 60, levels.at(second)}; });
    }
    /** Until the simulated trainer is connected and pedals or stands. */
    void connectTrainer(bool pedals) {
        trainer.setPaused(!pedals);
        trainer.advance(1);
        app->resistance()->update(&trainer, 0);
        app->live()->update(&trainer);
    }
    bool nothingRuns() const { return replay->id().isEmpty() && !plan->active() && !shown->active(); }
};

TEST_F(MobeatzReplayTest, SetsVorgabeAndVorlageTogether) {
    QSignalSpy changed(replay, &Replay::changed);
    ASSERT_TRUE(replay->start(id, false));
    EXPECT_EQ(id, replay->id());
    EXPECT_EQ(1, changed.count());
    EXPECT_EQ(id, shown->id());
    EXPECT_EQ("60x6 60x14", text(TrainingPlan::groupsFromVariant({QVariantMap{{"times", 1}, {"sections", plan->sections()}}})
                                     .constFirst().sections));
    EXPECT_EQ("Nachfahren: " + store->info(id).title(), plan->name());
    EXPECT_EQ(ResistanceControl::Nobody, app->resistance()->owner());
}

TEST_F(MobeatzReplayTest, TheAppSetsTheResistanceOnlyWhenAllowed) {
    connectTrainer(false);
    ASSERT_TRUE(replay->start(id, true));
    EXPECT_EQ(ResistanceControl::Plan, app->resistance()->owner());
    ASSERT_TRUE(replay->start(id, false)); // again, now without
    EXPECT_EQ(ResistanceControl::Nobody, app->resistance()->owner());
}

TEST_F(MobeatzReplayTest, WhateverIsTakenAwayTheOtherOneGoesToo) {
    replay->start(id, false);
    replay->stop();
    EXPECT_TRUE(nothingRuns());

    replay->start(id, false);
    plan->abort();
    EXPECT_TRUE(nothingRuns());

    replay->start(id, false);
    app->chooseTemplate(QString());
    EXPECT_TRUE(nothingRuns());

    replay->start(id, false);
    app->functions()->select({"elliptical"}); // neither targets nor history
    EXPECT_TRUE(nothingRuns());
}

TEST_F(MobeatzReplayTest, AnotherChoiceReplacesBoth) {
    const QString other = storeLevels(-2, {{100, 9}});
    replay->start(id, false);
    ASSERT_TRUE(app->loadPlan(QStringLiteral("locker")));
    EXPECT_TRUE(replay->id().isEmpty());
    EXPECT_FALSE(shown->active());
    EXPECT_EQ(QStringLiteral("locker"), plan->id());
    EXPECT_TRUE(plan->active());

    replay->start(id, false);
    ASSERT_TRUE(app->chooseTemplate(other));
    EXPECT_TRUE(replay->id().isEmpty());
    EXPECT_FALSE(plan->active());
    EXPECT_EQ(other, shown->id());

    replay->start(id, false);
    ASSERT_TRUE(replay->start(other, false));
    EXPECT_EQ(other, replay->id());
    EXPECT_EQ(other, shown->id());
    EXPECT_TRUE(plan->active());
}

TEST_F(MobeatzReplayTest, StoppedBeforeTheFirstTurnOfThePedalsLeavesNothing) {
    replay->start(id, false);
    program->clearRows(); // as homeform::Stop()
    connectTrainer(false);
    EXPECT_TRUE(nothingRuns());
}

TEST_F(MobeatzReplayTest, TheStoredTrainingRefersToBothAndTheNextOneIsFree) {
    replay->start(id, false);
    connectTrainer(true);
    ASSERT_TRUE(plan->started());
    const QString again = storeLevels(0, {{100, 6}}); // homeform::Stop() first stores and then ends the program
    EXPECT_EQ(id, store->info(again).templateId);
    EXPECT_EQ("nachfahren-" + id, store->info(again).plan);
    program->clearRows();
    connectTrainer(false);
    EXPECT_TRUE(nothingRuns());
}

// As MobeatzApp::resumeTraining() does it: the place in the plan is noted, the Vorlage is stored with the training
TEST_F(MobeatzReplayTest, GoesOnAfterFortsetzenAsLongAsBothAreThere) {
    replay->start(id, true);
    connectTrainer(true);
    ASSERT_TRUE(plan->started());
    const QJsonObject noted = plan->toJson();
    storeLevels(0, {{100, 6}});
    program->clearRows();
    connectTrainer(false);
    app->resistance()->allow(ResistanceControl::Nobody);
    ASSERT_TRUE(nothingRuns());

    plan->resume(noted, 80);
    ASSERT_TRUE(app->chooseTemplate(id));
    replay->resume();
    EXPECT_EQ(id, replay->id());
    EXPECT_EQ(1, plan->index()) << "in the second level";
    EXPECT_EQ(ResistanceControl::Nobody, app->resistance()->owner());
    replay->stop();
    EXPECT_TRUE(nothingRuns()) << "still taken away together";

    // The plan was over, the Vorlage alone is none any more
    plan->resume(noted, 500);
    ASSERT_TRUE(app->chooseTemplate(id));
    replay->resume();
    EXPECT_EQ(QString(), replay->id());
    EXPECT_TRUE(shown->active());

    // Another Vorgabe with the same Vorlage was no Nachfahren before
    ASSERT_TRUE(app->loadPlan(QStringLiteral("locker")));
    ASSERT_TRUE(app->chooseTemplate(id));
    replay->resume();
    EXPECT_EQ(QString(), replay->id());
}

// The column plan of a Standardtest has more than the id, and trained again it is no test
TEST_F(MobeatzReplayTest, AStandardtestTrainedAgainIsNone) {
    ASSERT_TRUE(store->set(id, {{"plan", "standardtest-12 begin=0 from=301 to=1501 warmUpPause=0 pause=0"}}));
    ASSERT_TRUE(replay->start(id, false));
    EXPECT_EQ(0, StandardTest::levelOf(plan->id()));
    connectTrainer(true);
    const QString again = storeLevels(0, {{100, 6}});
    EXPECT_EQ("nachfahren-" + id, store->info(again).plan);
    EXPECT_FALSE(app->standardTests()->isTest(again));
    EXPECT_TRUE(app->standardTests()->isTest(id));
}

TEST_F(MobeatzReplayTest, BeginsOnlyWithATraining) {
    EXPECT_EQ(QString(), replay->offer(id, false)["refusal"].toString());
    EXPECT_TRUE(replay->offer(id, true)["refusal"].toString().contains("beginnt mit dem Training"));
    connectTrainer(true);
    EXPECT_TRUE(replay->offer(id, false)["refusal"].toString().contains("beginnt mit dem Training"));
    EXPECT_FALSE(replay->start(id, true));
    EXPECT_TRUE(nothingRuns());
}

TEST_F(MobeatzReplayTest, ARefusedTrainingChangesNothing) {
    const QString without = storeLevels(-3, {{100, 0}});
    replay->start(id, false);
    EXPECT_TRUE(replay->offer(without, false)["refusal"].toString().contains("keinen Widerstand"));
    EXPECT_FALSE(replay->start(without, false));
    EXPECT_EQ(id, replay->id());
    EXPECT_TRUE(plan->active());
}

TEST_F(MobeatzReplayTest, SaysWhatComesAndWhatDoesNotFit) {
    QVariantMap offer = replay->offer(id, false);
    EXPECT_FALSE(offer["canAllow"].toBool()); // no trainer yet
    EXPECT_TRUE(offer["text"].toString().contains("2 Abschnitte, Stufe 6 bis 14. Es beginnt mit Stufe 6."));
    EXPECT_TRUE(offer["text"].toString().contains("sobald ein Trainer verbunden ist"));

    connectTrainer(false);
    offer = replay->offer(id, false);
    EXPECT_TRUE(offer["canAllow"].toBool());
    EXPECT_TRUE(offer["text"].toString().contains("Achtung: Verbunden ist der simulierte Trainer"));
    store->set(id, {{"simulated", 1}});
    EXPECT_FALSE(replay->offer(id, false)["text"].toString().contains("Achtung"));

    SmallTrainer small;
    app->resistance()->update(&small, 0);
    offer = replay->offer(id, false);
    EXPECT_TRUE(offer["text"].toString().contains("Achtung: Der verbundene Trainer geht nur bis Stufe 10"));

    Treadmill other;
    other.setPaused(true);
    app->resistance()->update(&other, 0);
    app->live()->update(&other);
    offer = replay->offer(id, false);
    EXPECT_FALSE(offer["canAllow"].toBool());
    EXPECT_TRUE(offer["text"].toString().contains(app->resistance()->refusal() + " Mobeatz zeigt nur an"));
}

/** The buttons: on the page of a training and in the question. */
class MobeatzReplayPageTest : public MobeatzReplayTest {
  protected:
    void open(Shell &shell, const QString &training) {
        QMetaObject::invokeMethod(shell.item.data(), "openPage", Q_ARG(QVariant, "TrainingsPage.qml"));
        QTest::qWait(50);
        shell.click(qPrintable("training-" + training));
        QTest::qWait(50);
        ASSERT_TRUE(shell["trainingPage"]);
    }
    /** The simulated trainer of the app, which its timer reads too. */
    void connectStanding() {
        manager.homeformLoaded = true;
        app->startSimulation();
        manager.device()->setPaused(true);
        ASSERT_TRUE(QTest::qWaitFor([this] { return app->resistance()->controllable() && app->live()->connected(); }, 3000));
        ASSERT_FALSE(app->live()->running());
    }
};

TEST_F(MobeatzReplayPageTest, AsksBeforeItStartsAndLetsThePersonDecideWhoSetsTheLevels) {
    connectStanding();
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        for (const bool allowed : {true, false}) {
            Shell shell(*app, size);
            open(shell, id);
            shell.click("replayButton");
            QTest::qWait(50);
            EXPECT_TRUE(nothingRuns());
            EXPECT_TRUE(shell.text("questionText").contains("Stufe 6 bis 14")) << qPrintable(shell.text("questionText"));
            QSignalSpy permission(app->resistance(), &ResistanceControl::changed);
            shell.click(allowed ? "answer1" : "answer2");
            EXPECT_EQ(id, replay->id());
            EXPECT_EQ(allowed, permission.count() > 0);
            QTest::qWait(50);
            EXPECT_FALSE(shell["trainingPage"]);

            open(shell, id);
            EXPECT_EQ(QStringLiteral("Nachfahren beenden"), shell.text("replayButton"));
            EXPECT_FALSE(shell["templateToggle"]->isVisible());
            shell.click("replayButton");
            EXPECT_TRUE(nothingRuns());
        }
    }
}

TEST_F(MobeatzReplayPageTest, TheCardBeforeTheStartNamesTheTrainingOnceAndFits) {
    connectStanding();
    replay->start(id, false);
    for (const QSize &size : {QSize(952, 427), QSize(427, 952)}) {
        Shell shell(*app, size);
        QTest::qWait(50);
        EXPECT_EQ("Simulierter Trainer\nNachfahren: " + shown->title(), shell.text("cardDevices"));
        QQuickItem *card = shell["card"];
        EXPECT_TRUE(QRectF(QPointF(0, 0), size).contains(card->mapRectToScene(QRectF(0, 0, card->width(), card->height()))));
    }
}

TEST_F(MobeatzReplayPageTest, WithoutATrainerThereIsNothingToAllow) {
    Shell shell(*app, QSize(427, 952));
    open(shell, id);
    shell.click("replayButton");
    QTest::qWait(50);
    EXPECT_EQ(QStringLiteral("Nachfahren"), shell.text("answer1"));
    EXPECT_FALSE(shell["answer2"]);
    shell.click("answerCancel");
    QTest::qWait(50);
    EXPECT_TRUE(nothingRuns());
    EXPECT_FALSE(shell["question"]);
    shell.click("replayButton");
    QTest::qWait(50);
    shell.click("answer1");
    EXPECT_EQ(id, replay->id());
    EXPECT_EQ(ResistanceControl::Nobody, app->resistance()->owner());
}

TEST_F(MobeatzReplayPageTest, SaysWhyATrainingCannotBeTrainedAgain) {
    const QString without = storeLevels(-3, {{100, 0}});
    Shell shell(*app, QSize(427, 952));
    open(shell, without);
    shell.click("replayButton");
    QTest::qWait(50);
    EXPECT_TRUE(shell.text("questionText").contains("keinen Widerstand"));
    EXPECT_FALSE(shell["answer1"]);
    QMetaObject::invokeMethod(shell.item.data(), "goBack"); // the button of Android closes only the question
    QTest::qWait(50);
    EXPECT_FALSE(shell["question"]);
    EXPECT_TRUE(shell["trainingPage"]);
}

TEST_F(MobeatzReplayPageTest, IsNotOfferedDuringATrainingInAPauseOrWithoutTheTargets) {
    connectStanding();
    manager.device()->setPaused(false);
    ASSERT_TRUE(QTest::qWaitFor([this] { return app->live()->seconds() > 0; }, 3000));
    manager.device()->setPaused(true);
    ASSERT_TRUE(QTest::qWaitFor([this] { return !app->live()->running(); }, 3000));
    Shell shell(*app, QSize(427, 952));
    open(shell, id);
    shell.click("replayButton");
    QTest::qWait(50);
    EXPECT_TRUE(shell.text("questionText").contains("beginnt mit dem Training"));
    app->functions()->select({"elliptical", "history"});
    QTest::qWait(50);
    EXPECT_FALSE(shell["replayButton"]->isVisible());
}

TEST_F(MobeatzReplayPageTest, Screenshots) {
    const QUrl url(QStringLiteral("qrc:/mobeatz/qml/TrainingsLayer.qml"));
    const QVariant target = QVariant::fromValue(app.get()), trainings = QVariant::fromValue(store.get());
    const QVariantMap page{{"app", target}, {"trainings", trainings}, {"shownId", id}};
    EXPECT_TRUE(Screenshot().save(url, QStringLiteral("nachfahren-training"), page));
    connectStanding();
    QVariantMap question = page;
    question["replayOffer"] = replay->offer(id, false);
    EXPECT_TRUE(Screenshot().save(url, QStringLiteral("nachfahren-frage"), question));
    question["replayOffer"] = replay->offer(storeLevels(-3, {{100, 0}}), false);
    EXPECT_TRUE(Screenshot().save(url, QStringLiteral("nachfahren-abgelehnt"), question));
    replay->start(id, true);
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml")), QStringLiteral("nachfahren-bereit"), {{"app", target}}));
}
