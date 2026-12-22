#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "ellipticalsimulation.h"
#include "heartzones.h"
#include "mobeatzapp.h"
#include "page.h"
#include "screenshot.h"
#include "shell.h"
#include "statictrainer.h"
#include "trainingfiles.h"

#include <memory>

namespace {

/** The page between the end of a training and the form. What it computes is in trainingsummarytests.cpp. */
class MobeatzSummaryPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzSummaryPage")};
    QTemporaryDir folder;
    std::unique_ptr<bluetooth> manager;
    std::unique_ptr<TrainingStore> store;
    std::unique_ptr<MobeatzApp> app;
    const QDateTime evening{QDate(2026, 12, 20), QTime(18, 0)};

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.setValue(HeartZones::maximumKey, 180);
        settings.qsettings.sync();
        settings.activate();
        manager = std::make_unique<bluetooth>(false, QString(), true, true, 200, true, false, 4, 1.0, false);
        manager->homeformLoaded = true;
        store = std::make_unique<TrainingStore>(folder.path());
        app = std::make_unique<MobeatzApp>(manager.get());
        app->setTrainings(store.get());
    }
    /** A person who pedals with this cadence, every four minutes at the harder level. */
    QString add(int daysAgo, double rpm, int seconds = 2700, bool pulse = true, int hard = 17) {
        auto person = std::make_shared<EllipticalSimulation>();
        person->setPerson(rpm, 40);
        return storeTraining(*store, evening.addDays(-daysAgo), seconds, [=](int second) {
            person->setResistance(second % 480 < 240 ? 12 : hard);
            person->advance(false);
            return TrainingSecond{person->power(), pulse ? double(qRound(person->heart())) : 0, person->cadence(),
                                  person->resistance()};
        });
    }
    static bool shows(const Shell &shell, const char *name) { return shell[name] && shell[name]->isVisible(); }
    bool filled() {
        return QTest::qWaitFor([&] {
            return store->summary()->result()["read"].toBool() && !store->comparison()->running();
        }, 20000);
    }
};

} // namespace

TEST_F(MobeatzSummaryPageTest, ComesBeforeTheFormAndBothCanBeSkipped) {
    Shell shell(*app, landscape);
    const QString id = add(0, 60);
    QTest::qWait(100);
    ASSERT_TRUE(shows(shell, "summaryPage"));
    EXPECT_FALSE(shows(shell, "trainingForm"));
    shell.click("continueButton");
    QTest::qWait(50);
    EXPECT_FALSE(shows(shell, "summaryPage"));
    ASSERT_TRUE(shows(shell, "trainingForm"));
    shell.click("cancelButton");
    QTest::qWait(50);
    EXPECT_FALSE(shows(shell, "trainingForm"));
    EXPECT_FALSE(shows(shell, "trainingPage"));
    EXPECT_EQ(1, store->all().size());
    EXPECT_EQ(QString(), store->info(id).kind);
    EXPECT_TRUE(store->summary()->result().isEmpty()); // nothing goes on behind the closed page

    // The same with the back button
    add(-1, 60);
    QTest::qWait(100);
    ASSERT_TRUE(shows(shell, "summaryPage"));
    QMetaObject::invokeMethod(shell.item.data(), "goBack");
    QTest::qWait(50);
    EXPECT_FALSE(shows(shell, "summaryPage"));
    EXPECT_TRUE(shows(shell, "trainingForm"));
    QMetaObject::invokeMethod(shell.item.data(), "goBack");
    QTest::qWait(50);
    EXPECT_FALSE(shell.item->property("canGoBack").toBool());
}

TEST_F(MobeatzSummaryPageTest, ShowsValuesBestsAndTheLastSimilarTraining) {
    add(10, 60);
    Shell shell(*app, portrait);
    add(0, 62);
    QTest::qWait(100);
    ASSERT_TRUE(filled());
    QTest::qWait(50);
    EXPECT_EQ("45:00", shell.text("summary-seconds").toStdString());
    EXPECT_EQ("45:00", shell.text("before-seconds").toStdString());
    EXPECT_NE("–", shell.text("before-averagePower").toStdString());
    EXPECT_TRUE(shell.text("comparisonText").startsWith(QStringLiteral("Effizienz")));
    EXPECT_TRUE(shows(shell, "newBest-best20"));
    EXPECT_NE(-1, shell.text("newBestBefore-best20").indexOf(QStringLiteral("am 10.12.2026")));
    EXPECT_TRUE(shows(shell, "zoneTime2"));
    EXPECT_TRUE(shows(shell, "summary-efficiencyDrop"));
}

TEST_F(MobeatzSummaryPageTest, LeavesOutWhatTheTrainingDoesNotHave) {
    Shell shell(*app, portrait);
    add(0, 60, 600, false);
    QTest::qWait(100);
    ASSERT_TRUE(filled());
    QTest::qWait(50);
    EXPECT_TRUE(shows(shell, "noPulseNote"));
    EXPECT_FALSE(shell["zoneTime2"]);
    EXPECT_FALSE(shell["summary-efficiencyDrop"]);
    EXPECT_FALSE(shell["summary-pulseAtPower"]);
    EXPECT_FALSE(shows(shell, "before-seconds"));
    EXPECT_TRUE(shell.text("bestsNote").startsWith(QStringLiteral("Dein erstes Training"))) << shell.text("bestsNote").toStdString();
}

TEST_F(MobeatzSummaryPageTest, MakesRoomForANewTraining) {
    Shell shell(*app, landscape);
    StaticTrainer trainer(100, 120, 60, 6);
    trainer.setSeconds(900);
    app->live()->update(&trainer); // it ends without the button, e.g. on the trainer
    add(0, 60);
    QTest::qWait(100);
    ASSERT_TRUE(shows(shell, "summaryPage"));
    app->live()->update(&trainer);
    QTest::qWait(50);
    EXPECT_TRUE(shows(shell, "summaryPage")); // still the old one
    trainer.setSeconds(0);
    app->live()->update(&trainer);
    trainer.setSeconds(1);
    app->live()->update(&trainer);
    QTest::qWait(50);
    EXPECT_FALSE(shows(shell, "summaryPage"));
    EXPECT_FALSE(shows(shell, "trainingForm")); // nor this over the running training
    EXPECT_EQ(1, store->all().size());
}

TEST_F(MobeatzSummaryPageTest, IsNotCoveredByTheQuestionForTheWeight) {
    Shell shell(*app, landscape);
    const auto open = [&] { // the app comes back to the front, the weight was never entered
        QMetaObject::invokeMethod(shell.item.data(), "appOpened");
        QTest::qWait(50);
    };
    add(0, 60);
    QTest::qWait(100);
    ASSERT_TRUE(shows(shell, "summaryPage"));
    open();
    EXPECT_FALSE(shell["weightReminder"]);
    shell.click("continueButton");
    QTest::qWait(50);
    open();
    EXPECT_FALSE(shell["weightReminder"]); // nor the form
    shell.click("cancelButton");
    QTest::qWait(50);
    open();
    EXPECT_TRUE(shell["weightReminder"]);
}

TEST_F(MobeatzSummaryPageTest, LeadsToTheResultOfAStandardtest) {
    Shell shell(*app, portrait);
    const QString id = add(0, 60, 1800, true, 12);
    store->set(id, {{"plan", "standardtest-12 begin=0 from=301 to=1501"}, {"kind", "test"}});
    QTest::qWait(100);
    ASSERT_TRUE(shows(shell, "summaryPage"));
    EXPECT_FALSE(shell["trainingPage"]); // read later, this page has to be there at once
    EXPECT_TRUE(shell.text("comparisonText").startsWith(QStringLiteral("Standardtest")));
    shell.click("continueButton");
    QTest::qWait(50);
    shell.click("cancelButton");
    QTest::qWait(50);
    ASSERT_TRUE(shows(shell, "testResult"));
    EXPECT_NE(-1, shell.text("testStatement").indexOf(QStringLiteral("erste gewertete Test"))) << shell.text("testStatement").toStdString() << shell.text("testReasons").toStdString();
}

TEST_F(MobeatzSummaryPageTest, IsPictured) {
    add(30, 58);
    add(12, 64, 2500);
    const QString good = add(5, 65.5), noPulse = add(4, 60, 1500, false), brief = add(3, 60, 170);
    const QString simulated = add(2, 60, 900);
    store->set(simulated, {{"simulated", 1}});
    const QString test = add(1, 60, 1800, true, 12);
    store->set(test, {{"plan", "standardtest-12 begin=0 from=301 to=1501"}, {"kind", "test"}});
    Screenshot screenshot;
    const auto picture = [&](const char *name, const QString &id, bool wait = true) {
        store->summary()->show(id);
        if (wait) {
            ASSERT_TRUE(filled());
        }
        EXPECT_TRUE(screenshot.save(QUrl(QStringLiteral("qrc:/mobeatz/qml/TrainingsLayer.qml")), QLatin1String(name),
                                    {{"trainings", QVariant::fromValue(store.get())}, {"summaryId", id}}));
    };
    picture("zusammenfassung", good);
    picture("zusammenfassung-ohne-puls", noPulse);
    picture("zusammenfassung-kurz", brief);
    picture("zusammenfassung-simuliert", simulated);
    picture("zusammenfassung-test", test);
    app.reset();
    store = std::make_unique<TrainingStore>(folder.filePath("leer"));
    picture("zusammenfassung-erstes", add(0, 60));
}
