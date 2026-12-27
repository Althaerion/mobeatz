#include "bodydata.h"
#include "Tools/testsettings.h"
#include "appfunctions.h"
#include "livestate.h"
#include "statictrainer.h"
#include "testhealthconnect.h"
#include "trainingfiles.h"

#include <QJsonArray>
#include <QTest>
#include <gtest/gtest.h>
#include <memory>

class MobeatzHealthConnectTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzHealthConnect")};
    QTemporaryDir folder;
    const QDateTime start = QDateTime(QDate(2026, 12, 20), QTime(14, 28, 53), Qt::UTC);
    std::unique_ptr<TrainingStore> store;
    std::unique_ptr<TestHealthConnect> health;

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.setValue("mobeatz/wizard_done", true);
        settings.activate();
        startApp();
    }
    void startApp() {
        health.reset();
        store = std::make_unique<TrainingStore>(folder.path());
        health = std::make_unique<TestHealthConnect>(store.get());
        health->start();
    }
    QString state(const QString &id) { return store->info(id).transferState; }
};

TEST_F(MobeatzHealthConnectTest, SendsAFinishedTrainingByItself) {
    const QString id = storeTraining(*store, start, 600, [](int s) {
        return TrainingSecond{s == 0 ? 0.0 : 150.0, s == 1 ? 0.0 : 130.0, 72, 6};
    });
    ASSERT_EQ(1, health->sent.size());
    const QJsonObject training = health->sent.at(0);
    EXPECT_EQ(id, training["id"].toString());
    EXPECT_EQ(QString(), training["title"].toString());
    EXPECT_FALSE(training["simulated"].toBool());
    EXPECT_EQ(start.toSecsSinceEpoch(), qint64(training["start"].toDouble()));
    EXPECT_EQ("crosstrainer", training["device"].toString());
    ASSERT_EQ(600, training["power"].toArray().size());
    ASSERT_EQ(600, training["heart"].toArray().size());
    ASSERT_EQ(600, training["cadence"].toArray().size());
    EXPECT_TRUE(training["power"].toArray().at(0).isNull()); // 0 W while pedaling is no value
    EXPECT_TRUE(training["heart"].toArray().at(1).isNull());
    EXPECT_EQ(150, training["power"].toArray().at(9).toDouble());
    EXPECT_EQ(130, training["heart"].toArray().at(9).toDouble());
    EXPECT_EQ(72, training["cadence"].toArray().at(9).toDouble());
    EXPECT_NEAR(599 * 8 / 3600.0, training["distance"].toDouble(), 0.01); // km
    EXPECT_NEAR(90, training["calories"].toDouble(), 1);
    ASSERT_EQ(600, training["speed"].toArray().size());
    EXPECT_NEAR(8, training["speed"].toArray().at(9).toDouble(), 0.1);
    // Without what the body burns at rest: about 1674 kcal a day with the default body data
    EXPECT_NEAR(training["calories"].toDouble() - 1674 / 144.0, training["activeCalories"].toDouble(), 0.1);

    EXPECT_EQ("waiting", state(id));
    health->onResult(id, "sent", "Es fehlt: Puls (keine Berechtigung).");
    EXPECT_EQ("sent", state(id));
    EXPECT_EQ("Es fehlt: Puls (keine Berechtigung).", store->info(id).transferError);
}

TEST_F(MobeatzHealthConnectTest, AGapHasNothingButThePulse) {
    QList<SessionLine> lines = trainingLines(start, 600);
    for (int second = 200; second < 400; second++)
        lines[second].setMissing(130);
    QTemporaryDir folder;
    store->finish(writeTraining(folder.filePath("gap.fit"), lines));
    ASSERT_EQ(1, health->sent.size());
    const QJsonObject training = health->sent.at(0);
    ASSERT_EQ(600, training["power"].toArray().size());
    for (const char *course : {"power", "cadence", "speed"})
        EXPECT_TRUE(training[QLatin1String(course)].toArray().at(300).isNull()) << course;
    EXPECT_EQ(130, training["heart"].toArray().at(300).toDouble());
    EXPECT_NEAR(training["calories"].toDouble() - 1674.0 * 400 / 86400, training["activeCalories"].toDouble(), 0.1);
}

TEST_F(MobeatzHealthConnectTest, CountsTheActiveCaloriesWithTheEnteredBodyData) {
    QSettings().setValue(QZSettings::age, 40);
    ASSERT_EQ(QString(), BodyData().save("95", "190", "Female"));
    storeTraining(*store, start, 600, [](int) { return TrainingSecond{150, 130, 72, 6}; });
    ASSERT_EQ(1, health->sent.size());
    const double atRest = 10 * 95 + 6.25 * 190 - 5 * 40 - 161; // kcal a day
    EXPECT_NEAR(health->sent.at(0)["calories"].toDouble() - atRest / 144, health->sent.at(0)["activeCalories"].toDouble(), 0.1);
}

TEST_F(MobeatzHealthConnectTest, SendsTheOwnNameAndTheCorrections) {
    const QString id = storeTraining(*store, start, 60, [](int) { return TrainingSecond{200, 130, 100, 6}; });
    store->set(id, {{"name", "Abendrunde"}, {"power_factor", 0.5}, {"cadence_factor", 0.5}});
    EXPECT_TRUE(health->send(id));
    ASSERT_EQ(2, health->sent.size());
    EXPECT_EQ("Abendrunde", health->sent.at(1)["title"].toString());
    EXPECT_EQ(100, health->sent.at(1)["power"].toArray().at(5).toDouble());
    EXPECT_EQ(50, health->sent.at(1)["cadence"].toArray().at(5).toDouble());
}

// Health Connect gets times of day: they go on in a pause
TEST_F(MobeatzHealthConnectTest, SendsThePauses) {
    StaticTrainer trainer(100, 120, 60, 6);
    LiveState live;
    qint64 now = 1800000000000;
    for (int i = 0; i < 20; i++) {
        trainer.setPaused(i >= 10 && i < 15);
        trainer.setSeconds(i < 10 ? i : i < 15 ? 9 : i - 5);
        live.update(&trainer);
        store->track(live, QString(), {}, QString(), now += 1000);
    }
    storeTraining(*store, start, 60);
    ASSERT_EQ(1, health->sent.size());
    EXPECT_EQ((QJsonArray{9, 5}), health->sent.at(0)["pauses"].toArray());
}

// Stopped twice before the next second of the training: both belong to the same one, also when it is sent again
TEST_F(MobeatzHealthConnectTest, SendsPausesOfTheSameSecondAgainAfterARefusal) {
    StaticTrainer trainer(100, 120, 60, 6);
    LiveState live;
    qint64 now = 1800000000000;
    for (int i = 0; i < 20; i++) {
        trainer.setPaused(i >= 10 && i < 17 && i != 14);
        trainer.setSeconds(i < 10 ? i : i < 17 ? 9 : i - 7);
        live.update(&trainer);
        store->track(live, QString(), {}, QString(), now += 1000);
    }
    const QString id = storeTraining(*store, start, 60);
    health->onResult(id, "failed", "Health Connect lehnt die Werte ab.");
    ASSERT_EQ(1, health->openCount());
    EXPECT_TRUE(health->send(id));
    ASSERT_EQ(2, health->sent.size());
    EXPECT_EQ((QJsonArray{9, 4, 9, 2}), health->sent.at(1)["pauses"].toArray());
    EXPECT_EQ(60, health->sent.at(1)["power"].toArray().size());
    health->onResult(id, "sent", "");
    EXPECT_EQ(0, health->openCount());
}

TEST_F(MobeatzHealthConnectTest, WhatWentWithoutAPermissionIsOpen) {
    const QString id = storeTraining(*store, start, 60);
    health->onResult(id, "sent", "Es fehlt: Puls (Health Connect lehnt die Werte ab).");
    EXPECT_EQ(0, health->openCount()); // sending it again helps nobody
    health->onResult(id, "sent", "Es fehlt: Puls (keine Berechtigung), Leistung (keine Berechtigung).");
    EXPECT_EQ(1, health->openCount());

    health->onStatus("missing", {"Puls", "Leistung"});
    QCoreApplication::processEvents();
    EXPECT_EQ(1, health->sent.size());
    health->onStatus("missing", {"Leistung"}); // one more is allowed
    QCoreApplication::processEvents();
    EXPECT_EQ(2, health->sent.size());
    health->onResult(id, "sent", "Es fehlt: Leistung (keine Berechtigung).");
    health->onStatus("missing", {"Leistung", "Puls"}); // one is taken away
    QCoreApplication::processEvents();
    EXPECT_EQ(2, health->sent.size());

    // allowed while the app was closed
    startApp();
    health->onStatus("ready", {});
    EXPECT_TRUE(QTest::qWaitFor([this] { return health->sent.size() == 1; }));
}

// Each reads its file: many at once would hold up the training
TEST_F(MobeatzHealthConnectTest, SendsOneAfterTheOther) {
    for (int day = 1; day <= 3; day++)
        health->onResult(storeTraining(*store, start.addDays(-day), 60), "failed", "Grund.");
    const int before = health->sent.size();
    health->sendOpen();
    health->sendOpen(); // tapped twice
    EXPECT_EQ(before, health->sent.size());
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    EXPECT_LT(health->sent.size(), before + 3);
    EXPECT_TRUE(QTest::qWaitFor([&] { return health->sent.size() == before + 3; }));
    QTest::qWait(50);
    EXPECT_EQ(before + 3, health->sent.size());
}

TEST_F(MobeatzHealthConnectTest, ASecondExportOfTheSameTrainingGoesOnlyIfItIsLonger) {
    const QString id = storeTraining(*store, start, 60);
    health->onResult(id, "sent", "");
    EXPECT_EQ(id, storeTraining(*store, start, 60));
    EXPECT_EQ(1, health->sent.size());
    EXPECT_EQ("sent", state(id));

    EXPECT_EQ(id, storeTraining(*store, start, 90));
    ASSERT_EQ(2, health->sent.size());
    EXPECT_EQ(id, health->sent.at(1)["id"].toString());
    EXPECT_EQ(90, health->sent.at(1)["power"].toArray().size());
    EXPECT_EQ("waiting", state(id));
}

// Android writes under the id: the same one replaces what is there
TEST_F(MobeatzHealthConnectTest, AResumedTrainingGoesAgainWithTheSameIdAndThePause) {
    const QString id = storeTraining(*store, start, 60);
    health->onResult(id, "sent", "");
    ASSERT_TRUE(store->resume(id, start.addSecs(300).toMSecsSinceEpoch()));
    StaticTrainer trainer(100, 120, 60, 6);
    trainer.setSeconds(60);
    LiveState live;
    live.update(&trainer);
    store->track(live, QString(), {}, QString(), start.addSecs(300).toMSecsSinceEpoch());
    EXPECT_EQ(1, health->sent.size()) << "not before it is over";
    EXPECT_EQ(id, storeTraining(*store, start, 90));
    ASSERT_EQ(2, health->sent.size());
    EXPECT_EQ(id, health->sent.at(1)["id"].toString());
    EXPECT_EQ(90, health->sent.at(1)["power"].toArray().size());
    EXPECT_EQ((QJsonArray{59, 240}), health->sent.at(1)["pauses"].toArray());
}

TEST_F(MobeatzHealthConnectTest, AFailureKeepsItsReasonUntilItIsSentAgain) {
    const QString id = storeTraining(*store, start, 60);
    health->onResult(id, "failed", "Health Connect antwortet nicht.");
    EXPECT_EQ("failed", state(id));
    EXPECT_EQ("Health Connect antwortet nicht.", store->info(id).transferError);
    EXPECT_EQ("failed", store->details(id)["transferState"].toString());
    EXPECT_EQ("Health Connect antwortet nicht.", store->details(id)["transferError"].toString());
    EXPECT_EQ(1, health->openCount());

    EXPECT_TRUE(health->send(id));
    EXPECT_EQ("waiting", state(id));
    EXPECT_EQ("", store->info(id).transferError);
    health->onResult(id, "sent", "");
    EXPECT_EQ(0, health->openCount());
}

TEST_F(MobeatzHealthConnectTest, NeverSendsASimulatedTraining) {
    const QString id = storeTraining(*store, start, 60);
    store->set(id, {{"simulated", 1}, {"transfer_state", "failed"}});
    EXPECT_FALSE(health->send(id));
    EXPECT_EQ(0, health->openCount());
    health->sendOpen();
    startApp();
    QTest::qWait(20);
    EXPECT_EQ(0, health->sent.size());
}

TEST_F(MobeatzHealthConnectTest, DoesNotSendATrainingThatIsSimulatedFromTheStart) {
    fakeSimulatedTraining(*store, start);
    ASSERT_EQ(1, store->all().size());
    ASSERT_TRUE(store->all().at(0).simulated);
    EXPECT_EQ(0, health->sent.size());
    EXPECT_EQ("", store->all().at(0).transferState);
}

TEST_F(MobeatzHealthConnectTest, AMissingFileIsAFailureWithAReason) {
    const QString id = storeTraining(*store, start, 60);
    ASSERT_TRUE(QFile::remove(folder.filePath("Trainings/" + id + ".fit")));
    EXPECT_FALSE(health->send(id));
    EXPECT_EQ("failed", state(id));
    EXPECT_EQ("Die Trainingsdatei fehlt oder ist beschädigt.", store->info(id).transferError);
    EXPECT_FALSE(health->send("unbekannt"));
}

// The app was closed before Health Connect had answered
TEST_F(MobeatzHealthConnectTest, FinishesAtTheNextStartWhatWasWaiting) {
    const QString waiting = storeTraining(*store, start, 60);
    const QString failed = storeTraining(*store, start.addDays(-1), 60);
    const QString old = storeTraining(*store, start.addDays(-2), 60);
    health->onResult(failed, "failed", "Grund.");
    store->set(old, {{"transfer_state", ""}});
    startApp();
    QTest::qWait(50);
    ASSERT_EQ(1, health->sent.size()); // a failure waits for the person, the old one was never meant to go
    EXPECT_EQ(waiting, health->sent.at(0)["id"].toString());
}

TEST_F(MobeatzHealthConnectTest, SendsWhatIsOpenAsSoonAsThePermissionsAreThere) {
    health->onStatus("missing", {"Trainings", "Puls"});
    EXPECT_EQ("missing", health->status());
    EXPECT_EQ((QStringList{"Trainings", "Puls"}), health->missing());
    const QString id = storeTraining(*store, start, 60);
    health->onResult(id, "failed", "Die Berechtigung, Trainings zu schreiben, fehlt.");
    ASSERT_EQ(1, health->sent.size());

    health->onStatus("ready", {});
    EXPECT_EQ("ready", health->status());
    EXPECT_TRUE(QTest::qWaitFor([this] { return health->sent.size() == 2; }));
    health->onResult(id, "failed", "Health Connect antwortet nicht.");
    health->onStatus("ready", {}); // checked again, nothing new
    QTest::qWait(20);
    EXPECT_EQ(2, health->sent.size());
}

TEST_F(MobeatzHealthConnectTest, AsksForPermissionsByItselfOnlyOnce) {
    EXPECT_EQ(QStringList{"refresh"}, health->asked);
    health->onStatus("missing", {"Trainings"});
    EXPECT_EQ((QStringList{"refresh", "requestAtStart"}), health->asked);
    health->onStatus("missing", {"Trainings"});
    startApp();
    health->onStatus("missing", {"Trainings"});
    EXPECT_EQ(QStringList{"refresh"}, health->asked);
    health->requestPermissions(); // a person always can
    health->openSettings();
    EXPECT_EQ((QStringList{"refresh", "requestByPerson", "openSettings"}), health->asked);
}

TEST_F(MobeatzHealthConnectTest, TheTrainingsDoNotDependOnWeightAndHeight) {
    const QStringList body{"Gewicht lesen", "Größe schreiben"};
    health->onStatus("ready", {}, body);
    EXPECT_EQ("ready", health->status());
    EXPECT_EQ(QStringList(), health->missing());
    EXPECT_EQ(body, health->bodyMissing());
    const QString id = storeTraining(*store, start, 60);
    ASSERT_EQ(1, health->sent.size());
    health->onResult(id, "failed", "Health Connect antwortet nicht.");
    int granted = 0;
    QObject::connect(health.get(), &HealthConnect::bodyGranted, [&] { granted++; });
    health->onStatus("ready", {}, body);
    EXPECT_EQ(0, granted);
    health->onStatus("ready", {}, {"Größe schreiben"});
    EXPECT_EQ(1, granted);
    QTest::qWait(20);
    EXPECT_EQ(1, health->sent.size()) << "no training was waiting for that";
}

TEST_F(MobeatzHealthConnectTest, AsksForWeightAndHeightByItselfOnlyOnce) {
    const QStringList body{"Gewicht lesen", "Gewicht schreiben"};
    QSettings().setValue("mobeatz/health_connect_asked", true); // updated from build 41
    health->asked.clear();
    health->onStatus("ready", {}, body);
    health->onStatus("ready", {}, body);
    EXPECT_EQ(QStringList{"requestBodyAtStart"}, health->asked);
    startApp();
    health->onStatus("missing", {"Puls"}, body);
    EXPECT_EQ(QStringList{"refresh"}, health->asked);
    health->requestBodyPermissions();
    EXPECT_EQ((QStringList{"refresh", "requestBodyByPerson"}), health->asked);
}

// One question for all of it, not two in a row
TEST_F(MobeatzHealthConnectTest, ANewInstallationAsksForEverythingTogether) {
    health->asked.clear();
    health->onStatus("missing", {"Trainings"}, {"Gewicht lesen"});
    health->onStatus("missing", {"Trainings"}, {"Gewicht lesen"});
    health->onStatus("ready", {}, {"Gewicht lesen"});
    EXPECT_EQ(QStringList{"requestAtStart"}, health->asked);
}

TEST_F(MobeatzHealthConnectTest, DoesNotAskBeforeTheWizardIsDone) {
    QSettings().setValue("mobeatz/wizard_done", false);
    health->onStatus("missing", {"Trainings"});
    EXPECT_FALSE(health->asked.contains("requestAtStart"));
    QSettings().setValue("mobeatz/wizard_done", true);
    health->onStatus("missing", {"Trainings"});
    EXPECT_TRUE(health->asked.contains("requestAtStart"));
}

TEST_F(MobeatzHealthConnectTest, DoesNothingByItselfWhileTheFunctionIsOff) {
    const QString waiting = storeTraining(*store, start.addDays(-1), 60);
    AppFunctions().select({"elliptical", "history"});
    startApp();
    const QString id = storeTraining(*store, start, 60);
    health->onStatus("missing", {"Trainings"});
    health->onStatus("ready", {});
    QTest::qWait(20);
    EXPECT_EQ(0, health->sent.size());
    EXPECT_FALSE(health->asked.contains("requestAtStart"));
    EXPECT_EQ("", state(id));
    EXPECT_EQ("waiting", state(waiting));
}

// It may be in Health Connect already, from the app it comes from
TEST_F(MobeatzHealthConnectTest, AnImportedTrainingGoesOnlyByHand) {
    const auto import = [this](int seconds) {
        TrainingImport *importer = store->importer();
        importer->start({writeTraining(folder.filePath("old.fit"), trainingLines(start, seconds))}, "laufband");
        ASSERT_TRUE(QTest::qWaitFor([importer] { return !importer->running(); }, 20000));
    };
    import(60);
    import(90); // the longer file of the same training
    ASSERT_EQ(1, store->all().size());
    const TrainingInfo imported = store->all().at(0);
    EXPECT_EQ(90, imported.seconds);
    EXPECT_EQ(0, health->sent.size());
    EXPECT_EQ("", imported.transferState);
    startApp();
    health->onStatus("missing", {"Trainings"});
    health->onStatus("ready", {});
    EXPECT_EQ(0, health->sent.size());

    EXPECT_TRUE(health->send(imported.id));
    ASSERT_EQ(1, health->sent.size());
    EXPECT_EQ("laufband", health->sent.at(0)["device"].toString());
}

TEST_F(MobeatzHealthConnectTest, AnAnswerForADeletedTrainingChangesNothing) {
    const QString id = storeTraining(*store, start, 60);
    ASSERT_TRUE(store->remove(id, false));
    health->onResult(id, "sent", "");
    EXPECT_EQ(0, store->all().size());
}
