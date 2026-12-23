#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "mobeatzapp.h"
#include "page.h"
#include "screenshot.h"
#include "shell.h"
#include "testhealthconnect.h"
#include "trainingfiles.h"

#include <gtest/gtest.h>

class MobeatzHealthConnectPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzHealthConnectPage")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    std::unique_ptr<TestHealthConnect> health;
    const QDateTime start = QDateTime(QDate(2026, 12, 20), QTime(15, 28));

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        store = std::make_unique<TrainingStore>(folder.path());
        health = std::make_unique<TestHealthConnect>(store.get());
    }
    QVariantMap properties() { return {{"health", QVariant::fromValue<QObject *>(health.get())}}; }
    static bool shows(const Page &page, const char *name) { return page[name] && page[name]->isVisible(); }
    std::unique_ptr<Page> training(const QString &id) {
        return std::make_unique<Page>("TrainingsLayer.qml",
                                      QVariantMap{{"trainings", QVariant::fromValue(store.get())},
                                                  {"health", QVariant::fromValue<QObject *>(health.get())},
                                                  {"shownId", id}},
                                      landscape);
    }
};

TEST_F(MobeatzHealthConnectPageTest, NamesWhatIsMissingAndAsksForItWithOneTap) {
    health->onStatus("missing", {"Trainings", "Puls"});
    health->asked.clear();
    Page page("HealthConnectPage.qml", properties(), landscape);
    EXPECT_EQ("Berechtigungen fehlen", page.text("statusTitle"));
    EXPECT_TRUE(page.text("statusText").contains("Trainings, Puls")) << page.text("statusText").toStdString();
    page.click("grantButton");
    EXPECT_EQ(QStringList{"requestByPerson"}, health->asked);
    page.click("settingsButton");
    EXPECT_EQ((QStringList{"requestByPerson", "openSettings"}), health->asked);

    health->onStatus("ready", {});
    EXPECT_EQ("Bereit", page.text("statusTitle"));
    EXPECT_FALSE(shows(page, "grantButton"));
}

TEST_F(MobeatzHealthConnectPageTest, AsksForWeightAndHeightApart) {
    health->onStatus("ready", {}, {"Gewicht lesen", "Größe schreiben"});
    health->asked.clear();
    Page page("HealthConnectPage.qml", properties(), portrait);
    EXPECT_EQ("Bereit", page.text("statusTitle"));
    EXPECT_FALSE(shows(page, "grantButton"));
    EXPECT_TRUE(page.text("bodyText").contains("Gewicht lesen, Größe schreiben")) << page.text("bodyText").toStdString();
    page.click("grantBodyButton");
    EXPECT_EQ(QStringList{"requestBodyByPerson"}, health->asked);

    health->onStatus("ready", {});
    EXPECT_FALSE(shows(page, "grantBodyButton"));
    EXPECT_TRUE(page.text("bodyText").contains("neueste Eintrag"));
    EXPECT_TRUE(page.text("bodyText").contains("30 Tage")) << "older entries of other apps are never seen";
    health->onStatus("unavailable", {});
    EXPECT_FALSE(shows(page, "bodyText"));
}

TEST_F(MobeatzHealthConnectPageTest, SaysWhyNothingCanBeSent) {
    Page page("HealthConnectPage.qml", properties(), landscape);
    EXPECT_EQ("Wird geprüft", page.text("statusTitle"));
    health->onStatus("update", {});
    EXPECT_EQ("Health Connect fehlt oder ist veraltet", page.text("statusTitle"));
    EXPECT_FALSE(shows(page, "grantButton"));
    EXPECT_TRUE(shows(page, "settingsButton"));
    health->onStatus("unavailable", {});
    EXPECT_EQ("Auf diesem Gerät nicht verfügbar", page.text("statusTitle"));
    EXPECT_FALSE(shows(page, "settingsButton"));
}

TEST_F(MobeatzHealthConnectPageTest, SendsWhatIsOpen) {
    const QString first = storeTraining(*store, start, 60), second = storeTraining(*store, start.addDays(-1), 60);
    health->onResult(first, "failed", "Health Connect antwortet nicht.");
    health->onResult(second, "sent", "");
    health->sent.clear();
    Page page("HealthConnectPage.qml", properties(), landscape);
    ASSERT_TRUE(shows(page, "sendOpenButton"));
    page.click("sendOpenButton");
    ASSERT_EQ(1, health->sent.size());
    health->onResult(first, "sent", "");
    EXPECT_FALSE(shows(page, "sendOpenButton"));
}

TEST_F(MobeatzHealthConnectPageTest, ExplainsThatGoogleHealthNeedsItsOwnPermission) {
    Page page("HealthConnectPage.qml", properties(), portrait);
    EXPECT_TRUE(page.text("googleHealthHelp").contains("Google Health"));
    EXPECT_TRUE(page.text("googleHealthHelp").contains("eigene Leserechte"));
}

TEST_F(MobeatzHealthConnectPageTest, ATrainingShowsItsStateAndIsSentAgain) {
    const QString id = storeTraining(*store, start);
    auto page = training(id);
    EXPECT_EQ("Wird übertragen.", page->text("transferText"));
    EXPECT_FALSE(shows(*page, "sendButton"));

    health->onResult(id, "failed", "Health Connect antwortet nicht.");
    EXPECT_EQ("Fehlgeschlagen: Health Connect antwortet nicht.", page->text("transferText"));
    health->sent.clear();
    page->click("sendButton");
    EXPECT_EQ(1, health->sent.size());

    health->onResult(id, "sent", "Es fehlt: Puls (keine Berechtigung).");
    EXPECT_EQ("Übertragen. Es fehlt: Puls (keine Berechtigung).", page->text("transferText"));
    EXPECT_EQ("Erneut senden", page->text("sendButton"));

    store->set(id, {{"transfer_state", ""}, {"transfer_error", ""}});
    EXPECT_EQ("Nicht übertragen.", page->text("transferText"));
    EXPECT_EQ("Senden", page->text("sendButton"));
}

TEST_F(MobeatzHealthConnectPageTest, ASimulatedTrainingCannotBeSent) {
    fakeSimulatedTraining(*store, start);
    auto page = training(store->all().at(0).id);
    EXPECT_EQ("Simulierte Trainings werden nie übertragen.", page->text("transferText"));
    EXPECT_FALSE(shows(*page, "sendButton"));
}

TEST_F(MobeatzHealthConnectPageTest, OpensFromTheMenuUnlessTheFunctionIsOff) {
    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    MobeatzApp app(&manager);
    app.setTrainings(store.get());
    app.setHealth(health.get());
    const QString id = storeTraining(*store, start, 60);
    Shell shell(app, landscape);
    shell.click("menuButton");
    shell.click("menu_healthConnect");
    ASSERT_TRUE(shell["healthConnectPage"]);
    EXPECT_EQ("Wird geprüft", shell.text("statusTitle")); // the page has got the object
    shell.click("closeButton");

    QObject *layer = shell["trainingsLayer"];
    ASSERT_TRUE(layer);
    EXPECT_TRUE(layer->property("health").value<QObject *>());
    health->asked.clear();
    app.functions()->select({"elliptical", "history"});
    EXPECT_EQ(QStringList{"refresh"}, health->asked);
    EXPECT_FALSE(layer->property("health").value<QObject *>());
    shell.click("menuButton");
    EXPECT_FALSE(shell["menu_healthConnect"]->isVisible());
}

TEST_F(MobeatzHealthConnectPageTest, IsPictured) {
    const QString id = storeTraining(*store, start, 1200);
    health->onResult(id, "failed", "Die Berechtigung, Trainings zu schreiben, fehlt.");
    health->onStatus("missing", {"Trainings", "Puls", "Leistung"});
    Screenshot screenshot;
    const QUrl url(QStringLiteral("qrc:/mobeatz/qml/HealthConnectPage.qml"));
    const QUrl layer(QStringLiteral("qrc:/mobeatz/qml/TrainingsLayer.qml"));
    const QVariantMap trainings{{"trainings", QVariant::fromValue(store.get())},
                                {"health", QVariant::fromValue<QObject *>(health.get())}};
    EXPECT_TRUE(screenshot.save(url, "health-connect-fehlt", properties()));
    QVariantMap shown = trainings, list = trainings;
    shown["shownId"] = id;
    list["listOpen"] = true;
    EXPECT_TRUE(screenshot.save(layer, "training-fehlgeschlagen", shown));
    EXPECT_TRUE(screenshot.save(layer, "trainings-fehlgeschlagen", list));
    health->onStatus("ready", {}, {"Gewicht lesen", "Gewicht schreiben", "Größe lesen", "Größe schreiben"});
    EXPECT_TRUE(screenshot.save(url, "health-connect-ohne-gewicht", properties()));
    health->onStatus("ready", {});
    health->onResult(id, "sent", "");
    EXPECT_TRUE(screenshot.save(url, "health-connect-bereit", properties()));
    EXPECT_TRUE(screenshot.save(layer, "training-uebertragen", shown));
}
