#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "ellipticalsimulation.h"
#include "finditem.h"
#include "livestate.h"
#include "mobeatzapp.h"
#include "rawrecorder.h"
#include "screenshot.h"
#include "statictrainer.h"
#include "trainingfiles.h"
#include "trainingstore.h"

#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <gtest/gtest.h>
#include <memory>

namespace {

const QSize landscape(952, 427), portrait(427, 952);

/** The start page of Mobeatz in a window. */
class ShellWindow {
  public:
    ShellWindow(MobeatzApp &app, const QSize &size) {
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml")));
        item.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties(
            {{QStringLiteral("app"), QVariant::fromValue(&app)}})));
        if (!item) {
            qFatal("%s", qPrintable(component.errorString()));
        }
        window.resize(size);
        item->setParentItem(window.contentItem());
        item->setSize(size);
        window.show();
        EXPECT_TRUE(QTest::qWaitForWindowExposed(&window));
    }
    QQuickItem *operator[](const char *name) const { return findItem(item.data(), QLatin1String(name)); }
    bool shows(const char *name) const { return (*this)[name] && (*this)[name]->isVisible(); }
    std::string text(const char *name) const {
        QQuickItem *found = (*this)[name];
        return found ? found->property("text").toString().toStdString() : "not found";
    }
    void click(const char *name) {
        QTest::qWait(50); // the layout has settled
        QQuickItem *target = (*this)[name];
        ASSERT_TRUE(target && target->isVisible()) << name;
        // scrolls it into view as a finger would
        for (QQuickItem *parent = target->parentItem(); parent; parent = parent->parentItem()) {
            if (!parent->inherits("QQuickFlickable"))
                continue;
            const double top = target->mapToItem(parent->property("contentItem").value<QQuickItem *>(), QPointF()).y();
            const double highest = qMax(0.0, parent->property("contentHeight").toDouble() - parent->height());
            parent->setProperty("contentY", qBound(0.0, top + target->height() / 2 - parent->height() / 2, highest));
        }
        const QPointF center = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
        ASSERT_TRUE(QRectF(0, 0, window.width(), window.height()).contains(center)) << name << " is off the screen";
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
        QTest::qWait(50);
    }
    void type(const char *name, const QString &text) {
        ASSERT_TRUE((*this)[name]) << name;
        (*this)[name]->setProperty("text", text);
    }

    QQmlEngine engine;
    QQuickWindow window;
    QScopedPointer<QQuickItem> item;
};

} // namespace

class MobeatzTrainingsPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzTrainingsPage")};
    QTemporaryDir folder, qz, recordings;
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    QDateTime today = QDateTime::currentDateTime().addSecs(-7200);
    std::unique_ptr<TrainingStore> store;
    std::unique_ptr<MobeatzApp> app;

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.setValue(HeartZones::maximumKey, 182);
        settings.qsettings.setValue(HeartZones::restingKey, 58);
        settings.qsettings.sync();
        settings.activate();
        manager.homeformLoaded = true;
        RawRecorder::setFolder(recordings.path());
        start();
    }
    void TearDown() override { RawRecorder::setFolder(QString()); }
    /** The app starts (again). */
    void start() {
        app.reset();
        store.reset();
        store = std::make_unique<TrainingStore>(folder.path(), qz.path());
        app = std::make_unique<MobeatzApp>(&manager);
        app->setTrainings(store.get());
    }
    QString intervals(const QDateTime &start, int seconds = 1740) {
        auto simulation = std::make_shared<EllipticalSimulation>();
        simulation->restart();
        return storeTraining(*store, start, seconds, [simulation](int) {
            simulation->advance(false);
            return TrainingSecond{simulation->power(), simulation->heart(), simulation->cadence(), simulation->resistance()};
        });
    }
    void withRecording(const QString &id) {
        QFile file(recordings.filePath("1.mobraw"));
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_TRUE(store->set(id, {{"recordings", "1.mobraw"}}));
    }
};

TEST_F(MobeatzTrainingsPageTest, AsksForEntriesAfterATrainingAndTakesNoForAnAnswer) {
    ShellWindow page(*app, landscape);
    EXPECT_FALSE(page.shows("trainingForm"));
    const QString id = storeTraining(*store, today);
    QTest::qWait(100);
    page.click("continueButton"); // of the summary
    ASSERT_TRUE(page.shows("trainingForm"));
    // beside the heading, not over the fields
    EXPECT_LT(page["cancelButton"]->mapToScene(QPointF()).y(), 20);
    page.click("cancelButton");
    EXPECT_FALSE(page.shows("trainingForm"));
    EXPECT_EQ(QString(), store->info(id).kind);
}

TEST_F(MobeatzTrainingsPageTest, StoresWithoutAskingWhenTheHistoryIsOff) {
    app->functions()->select({"elliptical"});
    ShellWindow page(*app, landscape);
    storeTraining(*store, today);
    QTest::qWait(100);
    EXPECT_EQ(1, store->all().size());
    EXPECT_FALSE(page.shows("summaryPage"));
    EXPECT_FALSE(page.shows("trainingForm"));
}

TEST_F(MobeatzTrainingsPageTest, StoresTheEntries) {
    storeTraining(*store, today.addDays(-1));
    store->edit(store->all().at(0).id, {{"tags", "Keller"}});
    ShellWindow page(*app, portrait);
    const QString id = storeTraining(*store, today);
    QTest::qWait(100);
    page.click("continueButton");
    page.type("nameField", QStringLiteral("Hügel"));
    page.click("kind-intervall");
    page.click("effort-7");
    page.type("tagsField", QStringLiteral("Musik"));
    page.click("suggestion-Keller");
    page.type("noteField", QStringLiteral("Regen"));
    page.click("saveButton");
    EXPECT_FALSE(page.shows("trainingForm"));
    const TrainingInfo info = store->info(id);
    EXPECT_EQ("Hügel", info.name.toStdString());
    EXPECT_EQ("intervall", info.kind.toStdString());
    EXPECT_EQ(7, info.effort);
    EXPECT_EQ(QStringList({"Musik", "Keller"}), info.tags);
    EXPECT_EQ("Regen", info.note.toStdString());
}

TEST_F(MobeatzTrainingsPageTest, SaysWhereSimulatedTrainingsAreWhenThereAreNoOthers) {
    {
        ShellWindow page(*app, landscape);
        page.click("menuButton");
        page.click("menu_history");
        ASSERT_TRUE(page.shows("nothingFound"));
        EXPECT_EQ(std::string::npos, page.text("nothingFound").find("simuliert"));
    }
    store->set(storeTraining(*store, today), {{"simulated", 1}});
    ShellWindow page(*app, landscape);
    page.click("menuButton");
    page.click("menu_history");
    ASSERT_TRUE(page.shows("nothingFound"));
    EXPECT_NE(std::string::npos, page.text("nothingFound").find("nur simulierte"));
    QQuickItem *text = page["nothingFound"], *button = page["comparisonButton"];
    ASSERT_TRUE(text && button);
    EXPECT_GE(text->mapToScene(QPointF()).y(), button->mapToScene(QPointF(0, button->height())).y());
    page.click("simulatedFilter");
    EXPECT_FALSE(page.shows("nothingFound"));
}

TEST_F(MobeatzTrainingsPageTest, ListsFiltersAndShowsATraining) {
    const QString old = storeTraining(*store, today.addDays(-100));
    const QString hard = intervals(today);
    const QString simulated = storeTraining(*store, today.addSecs(3600));
    store->edit(old, {{"name", "Alt"}, {"tags", "Keller"}});
    store->edit(hard, {{"name", "Hügel"}, {"kind", "intervall"}});
    store->set(hard, {{"modes", "0 automatik,312 watt-halbiert"},
                      {"pulse_control", "60 started 6 100 130 8,125 raised 7 110 130 8"}});
    store->set(simulated, {{"simulated", 1}});
    ShellWindow page(*app, landscape);
    page.click("menuButton");
    page.click("menu_history");
    ASSERT_TRUE(page.shows("trainingsPage"));
    const auto row = [&](const QString &id) { return page.shows(qPrintable("training-" + id)); };
    EXPECT_TRUE(row(old) && row(hard));
    EXPECT_FALSE(row(simulated));

    page.click("period-28");
    EXPECT_TRUE(row(hard) && !row(old));
    page.click("period-0");
    page.click("tag-Keller");
    EXPECT_TRUE(row(old) && !row(hard));
    page.click("filterKind-intervall");
    EXPECT_FALSE(row(old) || row(hard));
    EXPECT_TRUE(page.shows("nothingFound"));
    page.click("tag-Keller"); // off again
    EXPECT_TRUE(row(hard) && !row(old));
    page.click("filterKind-intervall");
    page.click("simulatedFilter");
    EXPECT_TRUE(row(simulated));

    page.click(qPrintable("training-" + hard));
    ASSERT_TRUE(page.shows("trainingPage"));
    EXPECT_EQ("Hügel", page.text("trainingTitle"));
    EXPECT_EQ("29:00", page.text("value-Dauer"));
    EXPECT_EQ("Auswertung: Automatik, ab 5:12 Watt halbiert", page.text("evaluationText"));
    EXPECT_EQ("Puls halten:\n1:00 Eingeschaltet bei Stufe 6, Ziel 130 bpm, höchstens Stufe 8\n"
              "2:05 Stufe 6 auf 7: Puls 110 unter dem Ziel 130", page.text("pulseControlText"));
    const Training training = store->load(hard);
    EXPECT_EQ(QLocale(QLocale::German).toString(training.info.efficiency(), 'f', 2).toStdString(), page.text("value-Effizienz"));
    const int seconds = training.zoneSeconds(3);
    ASSERT_GT(seconds, 60);
    EXPECT_EQ(QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')).toStdString(),
              page.text("zoneTime3"));

    page.click("editButton");
    page.type("nameField", QStringLiteral("Berge"));
    page.click("device-cycling");
    page.click("saveButton");
    EXPECT_EQ("Berge", page.text("trainingTitle"));
    EXPECT_EQ("cycling", store->info(hard).device.toStdString());
    page.click("closeTrainingButton");
    EXPECT_FALSE(page.shows("trainingPage"));
    page.click("closeTrainingsButton");
    EXPECT_FALSE(page.shows("trainingsPage"));
}

TEST_F(MobeatzTrainingsPageTest, DeletesOnlyAfterAnAnswer) {
    const QString id = storeTraining(*store, today);
    withRecording(id);
    ShellWindow page(*app, portrait);
    page.click("menuButton");
    page.click("menu_history");
    page.click(qPrintable("training-" + id));
    page.click("deleteButton");
    ASSERT_TRUE(page.shows("question"));
    EXPECT_NE(std::string::npos, page.text("questionText").find("Rohdaten-Aufzeichnung")) << page.text("questionText");
    page.click("answerCancel");
    EXPECT_FALSE(page.shows("question"));
    EXPECT_EQ(1, store->all().size());

    page.click("deleteButton");
    page.click("answer1"); // the training alone
    EXPECT_EQ(0, store->all().size());
    EXPECT_FALSE(page.shows("trainingPage"));
    EXPECT_TRUE(page.shows("trainingsPage"));
    EXPECT_TRUE(QFile::exists(recordings.filePath("1.mobraw")));
}

TEST_F(MobeatzTrainingsPageTest, OffersATrainingThatWasCutOff) {
    LiveState live;
    StaticTrainer trainer(100, 120, 60, 6);
    trainer.setSeconds(1);
    live.update(&trainer);
    store->track(live, QString());
    writeTraining(qz.filePath("0QZ-backup-x.fit"), trainingLines(today, 540));
    start();
    Screenshot screenshot;
    EXPECT_TRUE(screenshot.save(QUrl(QStringLiteral("qrc:/mobeatz/qml/TrainingsLayer.qml")), "training-wiederherstellen",
                                {{"trainings", QVariant::fromValue(store.get())}}));
    ShellWindow page(*app, landscape);
    ASSERT_TRUE(page.shows("question"));
    EXPECT_NE(std::string::npos, page.text("questionText").find("9:00")) << page.text("questionText");
    page.click("answer1");
    EXPECT_FALSE(page.shows("question"));
    EXPECT_EQ(1, store->all().size());
    page.click("continueButton");
    EXPECT_TRUE(page.shows("trainingForm"));
}

TEST_F(MobeatzTrainingsPageTest, IsPictured) {
    const QString hard = intervals(QDateTime(QDate(2026, 12, 21), QTime(18, 30)));
    const QString easy = storeTraining(*store, QDateTime(QDate(2026, 12, 18), QTime(7, 5)), 1500);
    const QString noPulse = storeTraining(*store, QDateTime(QDate(2026, 12, 14), QTime(19, 0)), 3900,
                                          [](int) { return TrainingSecond{140, 0, 66, 9}; });
    const QString simulated = intervals(QDateTime(QDate(2026, 12, 10), QTime(12, 0)), 900);
    store->edit(hard, {{"name", "Hügel im Regen"}, {"kind", "intervall"}, {"tags", "Musik, Abend"}, {"effort", 8},
                       {"note", "Letzter Block war zäh, danach ging es wieder."}});
    store->edit(easy, {{"kind", "locker"}, {"tags", "Morgen"}});
    store->set(simulated, {{"simulated", 1}});
    store->set(hard, {{"modes", "0 automatik,312 watt-halbiert"}, {"heart_recovery", 28}});
    withRecording(hard);
    Screenshot screenshot;
    const auto picture = [&](const char *name, QVariantMap properties) {
        properties["trainings"] = QVariant::fromValue(store.get());
        EXPECT_TRUE(screenshot.save(QUrl(QStringLiteral("qrc:/mobeatz/qml/TrainingsLayer.qml")), QLatin1String(name), properties));
    };
    picture("trainings", {{"listOpen", true}, {"showSimulated", true}});
    picture("training", {{"shownId", hard}});
    picture("training-ohne-puls", {{"shownId", noPulse}});
    picture("training-angaben", {{"editedId", hard}});
    picture("training-angaben-neu", {{"editedId", noPulse}, {"editedIsNew", true}});
    picture("training-loeschen", {{"shownId", hard}, {"deleting", true}});
    app.reset(); // it still points to the store
    store = std::make_unique<TrainingStore>(folder.filePath("leer"));
    picture("trainings-leer", {{"listOpen", true}});
}
