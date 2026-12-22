#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "ellipticalsimulation.h"
#include "mobeatzapp.h"
#include "page.h"
#include "screenshot.h"
#include "shell.h"
#include "trainingfiles.h"

#include <memory>

namespace {

/** The way from the plans to a test and back to its result. How a test runs is in standardtestruntests.cpp. */
class MobeatzStandardTestPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzStandardTestPage")};
    QTemporaryDir folder;
    QScopedPointer<bluetooth> manager;
    QScopedPointer<TrainingStore> store;
    QScopedPointer<MobeatzApp> app;
    QScopedPointer<trainprogram> program;

    MobeatzStandardTestPageTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        manager.reset(new bluetooth(false, QString(), true, true, 200, true, false, 4, 1.0, false));
        manager->homeformLoaded = true;
        store.reset(new TrainingStore(folder.path()));
        app.reset(new MobeatzApp(manager.data()));
        app->setTrainings(store.data());
        app->live()->plan()->connectTo(app->resistance(), [this](const QList<trainrow> &rows, const QString &) {
            program.reset(new trainprogram(rows, manager.data()));
            return program.data();
        });
    }
    ~MobeatzStandardTestPageTest() override { ResistanceControl::instance()->allow(ResistanceControl::Nobody); }

    /** A person who pedals with this cadence, days ago. */
    QString test(int daysAgo, double rpm, const QString &plan, bool levels = true) {
        auto person = std::make_shared<EllipticalSimulation>();
        person->setPerson(rpm, 40);
        const QString id = storeTraining(*store, QDateTime::currentDateTime().addDays(-daysAgo), 1800, [=](int second) {
            person->setResistance(second < 300 || second >= 1500 ? 7 : 12);
            person->advance(false);
            return TrainingSecond{person->power(), double(qRound(person->heart())), person->cadence(),
                                  levels ? person->resistance() : 0};
        });
        store->set(id, {{QStringLiteral("plan"), plan}, {QStringLiteral("kind"), QStringLiteral("test")}});
        return id;
    }
    const QString whole = QStringLiteral("standardtest-12 begin=0 from=300 to=1500");

    static void open(Shell &shell) {
        shell.click("menuButton");
        shell.click("menu_targets");
        QTest::qWait(50);
        shell.click("standardTestButton");
        QTest::qWait(50);
        ASSERT_TRUE(shell["standardTestPage"]);
    }
    static void press(Shell &shell, const char *name) {
        ASSERT_TRUE(shell[name]) << name;
        QMetaObject::invokeMethod(shell[name], "clicked");
        QTest::qWait(50);
    }
};

TEST_F(MobeatzStandardTestPageTest, ChoosesALevelAndReturnsToThePlans) {
    Shell shell(*app, portrait);
    open(shell);
    EXPECT_FALSE(shell["testResult"]->isVisible());
    EXPECT_NE(-1, shell.text("testWarning").indexOf(QStringLiteral("Brich sofort ab")));
    EXPECT_FALSE(shell["testBegun"]->isVisible());
    press(shell, "testLevelMore");
    press(shell, "testLevelMore");
    EXPECT_EQ(QStringLiteral("Stufe 10"), shell["testLevel"]->property("text").toString());
    shell.click("chooseTestButton");
    QTest::qWait(50);
    EXPECT_FALSE(shell["standardTestPage"]);
    ASSERT_TRUE(shell["plansPage"]);
    EXPECT_EQ(QStringLiteral("standardtest-10"), app->live()->plan()->id());
    EXPECT_EQ(QStringLiteral("Standardtest, Stufe 10 beginnt mit dem Training."), shell.text("loadedText"));
}

TEST_F(MobeatzStandardTestPageTest, ProposesTheLastLevelAndShowsItsResult) {
    test(20, 60, whole);
    test(10, 70, whole);
    Shell shell(*app, portrait);
    open(shell);
    EXPECT_EQ(QStringLiteral("Stufe 12"), shell["testLevel"]->property("text").toString());
    ASSERT_TRUE(shell["testResult"]->isVisible());
    EXPECT_TRUE(shell.text("testStatement").startsWith(QStringLiteral("Effizienz +"))) << shell.text("testStatement").toStdString();
    EXPECT_NE(QStringLiteral("–"), shell.text("test-Pulsanstieg"));
    EXPECT_FALSE(shell["testLevelNote"]->isVisible());
    EXPECT_TRUE(shell["otherTest0"]);
    press(shell, "testLevelLess");
    EXPECT_FALSE(shell["testResult"]->isVisible());
    EXPECT_NE(-1, shell.text("testOutlook").indexOf(QStringLiteral("neue Vergleichsreihe")));
}

TEST_F(MobeatzStandardTestPageTest, SaysWhyATestDoesNotCountAndThatNoLevelWasReported) {
    const QString silent = test(3, 65, whole, false);
    const QString aborted = test(1, 65, QStringLiteral("standardtest-12 begin=0 from=300 to=900"));
    Shell shell(*app, portrait);
    QObject *layer = shell["trainingsLayer"];
    layer->setProperty("editedId", QString());
    layer->setProperty("shownId", aborted);
    QTest::qWait(50);
    EXPECT_EQ(QStringLiteral("Nicht gewertet"), shell.text("testStatement"));
    EXPECT_EQ(QStringLiteral("Die Wertung endete nach 10:00 von 20:00 Minuten."), shell.text("testReasons"));
    layer->setProperty("shownId", silent);
    QTest::qWait(50);
    EXPECT_TRUE(shell["testLevelNote"]->isVisible());
    EXPECT_EQ(QStringLiteral("Nicht gewertet: Die Wertung endete nach 10:00 von 20:00 Minuten."), shell.text("otherRemark0"));

    layer->setProperty("shownId", storeTraining(*store, QDateTime::currentDateTime().addDays(-2)));
    layer->setProperty("editedId", QString());
    QTest::qWait(50);
    EXPECT_FALSE(shell["testResult"]->isVisible());
}

TEST_F(MobeatzStandardTestPageTest, Screenshots) {
    test(40, 60, whole);
    test(30, 62, QStringLiteral("standardtest-12 begin=0 from=300 to=900"));
    const QString corrected = test(20, 64, whole);
    store->correct(corrected, 0.5, 1);
    test(12, 66, whole);
    const QString last = test(2, 70, whole);
    const QVariantMap properties{{QStringLiteral("app"), QVariant::fromValue(app.data())}};
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/StandardTestPage.qml")), QStringLiteral("standardtest"), properties));
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/PlansPage.qml")), QStringLiteral("vorgaben-test"), properties));
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/TrainingPage.qml")), QStringLiteral("test-ergebnis"),
                                  {{QStringLiteral("training"), store->details(last)},
                                   {QStringLiteral("test"), app->standardTests()->result(last)}}));
}

} // namespace
