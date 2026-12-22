#include "Tools/testsettings.h"
#include "backgrounddisplay.h"
#include "livestate.h"
#include "page.h"
#include "screenshot.h"
#include "statictrainer.h"

#include <QStringList>
#include <gtest/gtest.h>

namespace {

/** What a phone would have been told. */
struct Phone : BackgroundPlatform {
    QStringList notifications;
    void showNotification(const QString &title, const QString &text, const QString &chip) override {
        notifications.append(title + QStringLiteral(" | ") + text + QStringLiteral(" | ") + chip);
    }
    int awake = 0;
    void keepAwake() override { awake++; }
    bool allowed = true;
    bool mayShowWindow() override { return allowed; }
    int asked = 0;
    void askForWindow() override { asked++; }
    bool window = false;
    void showWindow(bool shown) override { window = shown; }
    QString values;
    void setWindowValues(const QString &json) override { values = json; }
    QString notification() const { return notifications.value(notifications.size() - 1); }
};

} // namespace

class MobeatzBackgroundDisplayTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzBackgroundDisplay")};
    Phone *phone = new Phone;
    BackgroundDisplay display{phone};
    LiveState live;
    qint64 now = 1000000;
    MobeatzBackgroundDisplayTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
    }
    void show(StaticTrainer &trainer, int seconds) {
        now += 1000;
        trainer.setSeconds(seconds);
        live.update(&trainer);
        display.update(live, now);
    }
};

TEST_F(MobeatzBackgroundDisplayTest, NotificationShowsPulseZonePowerAndTime) {
    StaticTrainer trainer(148, 142, 62, 12);
    show(trainer, 754);
    EXPECT_EQ(QStringLiteral("Puls 142 · Zone 3 Ausdauer | 148 W · 12:34 | 142 bpm"), phone->notification()) << qPrintable(phone->notification());
}

TEST_F(MobeatzBackgroundDisplayTest, NotificationMarksMissingValues) {
    StaticTrainer trainer(qQNaN(), qQNaN(), 62, 12);
    show(trainer, 4000);
    EXPECT_EQ(QStringLiteral("Puls – · Zone – | – W · 1:06:40 | 1:06:40"), phone->notification()) << qPrintable(phone->notification());
}

TEST_F(MobeatzBackgroundDisplayTest, NotificationTellsPauseAndBreak) {
    StaticTrainer trainer(148, 142, 62, 12);
    show(trainer, 60);
    trainer.setPaused(true);
    show(trainer, 60);
    EXPECT_EQ(QStringLiteral("Puls 142 · Zone 3 Ausdauer | Angehalten · 0 W · 1:00 | "), phone->notification()) << qPrintable(phone->notification());
    trainer.online = false;
    show(trainer, 60);
    EXPECT_EQ(QStringLiteral("Puls 142 · Zone 3 Ausdauer | Verbindung unterbrochen · – W · 1:00 | "),
              phone->notification()) << qPrintable(phone->notification());
}

TEST_F(MobeatzBackgroundDisplayTest, NotificationTellsWhenNoTrainerIsThere) {
    display.update(live, now);
    EXPECT_EQ(QStringLiteral("Mobeatz | Kein Trainer verbunden | "), phone->notification()) << qPrintable(phone->notification());
}

TEST_F(MobeatzBackgroundDisplayTest, NotificationIsSentOnlyWhenItChangesAndAtMostOnceASecond) {
    StaticTrainer trainer(148, 142, 62, 12);
    show(trainer, 60);
    show(trainer, 60);
    EXPECT_EQ(1, phone->notifications.size());
    trainer.setSeconds(61);
    live.update(&trainer);
    display.update(live, now += 200);
    EXPECT_EQ(2, phone->notifications.size());
    trainer.setSeconds(62);
    live.update(&trainer);
    display.update(live, now += 200);
    EXPECT_EQ(2, phone->notifications.size());
    display.update(live, now += 800);
    EXPECT_EQ(3, phone->notifications.size());
}

TEST_F(MobeatzBackgroundDisplayTest, PhoneStaysAwakeWhileATrainerIsConnected) {
    StaticTrainer trainer(148, 142, 62, 12);
    trainer.online = false;
    show(trainer, 0);
    EXPECT_EQ(0, phone->awake);
    trainer.online = true;
    show(trainer, 1);
    show(trainer, 2);
    EXPECT_EQ(1, phone->awake); // lasts some minutes
    now += 60000;
    show(trainer, 62);
    EXPECT_EQ(2, phone->awake);
}

TEST_F(MobeatzBackgroundDisplayTest, WindowIsOffUntilSwitchedOnAndIsRemembered) {
    StaticTrainer trainer(148, 142, 62, 12);
    EXPECT_FALSE(display.windowOn());
    display.setAppActive(false);
    show(trainer, 1);
    EXPECT_FALSE(phone->window);
    display.switchWindow(true);
    EXPECT_TRUE(display.windowOn());
    EXPECT_EQ(0, phone->asked);
    EXPECT_TRUE(BackgroundDisplay(new Phone).windowOn());
    display.switchWindow(false);
    EXPECT_FALSE(BackgroundDisplay(new Phone).windowOn());
}

TEST_F(MobeatzBackgroundDisplayTest, WindowIsShownOverOtherAppsOnly) {
    StaticTrainer trainer(148, 142, 62, 12);
    display.switchWindow(true);
    show(trainer, 1);
    EXPECT_FALSE(phone->window);
    display.setAppActive(false);
    show(trainer, 2);
    EXPECT_TRUE(phone->window);
    display.setAppActive(true);
    EXPECT_FALSE(phone->window);
}

TEST_F(MobeatzBackgroundDisplayTest, WindowStaysInABreakAndClosesSomeMinutesAfterTheTrainerIsGone) {
    StaticTrainer trainer(148, 142, 62, 12);
    display.switchWindow(true);
    display.setAppActive(false);
    trainer.online = false;
    show(trainer, 0);
    EXPECT_FALSE(phone->window);
    trainer.online = true;
    show(trainer, 1);
    trainer.online = false;
    show(trainer, 1);
    EXPECT_TRUE(phone->window);
    now += 10 * 60000;
    show(trainer, 1);
    EXPECT_FALSE(phone->window);
}

TEST_F(MobeatzBackgroundDisplayTest, PermissionIsAskedForOnlyAfterTheExplanation) {
    phone->allowed = false;
    display.switchWindow(true);
    EXPECT_FALSE(display.windowOn());
    EXPECT_TRUE(display.permissionMissing()); // the page explains it now
    EXPECT_EQ(0, phone->asked);
    display.askForPermission();
    EXPECT_EQ(1, phone->asked);

    display.setAppActive(false);
    display.setAppActive(true); // back without it
    EXPECT_FALSE(display.windowOn());
    EXPECT_TRUE(display.permissionMissing());
    display.setAppActive(false);
    phone->allowed = true;
    display.setAppActive(true);
    EXPECT_TRUE(display.windowOn());
    EXPECT_FALSE(display.permissionMissing());
}

TEST_F(MobeatzBackgroundDisplayTest, WindowIsOffAfterThePermissionWasTakenAway) {
    display.switchWindow(true);
    phone->allowed = false;
    display.setAppActive(true);
    EXPECT_FALSE(display.windowOn());
    EXPECT_TRUE(display.permissionMissing());
    display.switchWindow(false);
    EXPECT_FALSE(display.permissionMissing());
}

TEST_F(MobeatzBackgroundDisplayTest, WindowGetsTheValuesOfTheLiveState) {
    StaticTrainer trainer(qQNaN(), 142, 62, 12);
    show(trainer, 754);
    EXPECT_EQ(QString(), phone->values); // nobody sees it
    display.switchWindow(true);
    display.setAppActive(false);
    show(trainer, 755);
    EXPECT_EQ(QStringLiteral(R"({"heart":"142","power":"–","state":"","time":"12:35","zone":3,"zoneName":"Ausdauer"})"),
              phone->values);
    trainer.setPaused(true);
    show(trainer, 755);
    EXPECT_TRUE(phone->values.contains(QStringLiteral(R"("state":"Angehalten")")));
}

TEST_F(MobeatzBackgroundDisplayTest, PageExplainsThePermissionBeforeTheSystemAsks) {
    phone->allowed = false;
    Page page("BackgroundPage.qml", {{"background", QVariant::fromValue(&display)}}, portrait);
    EXPECT_FALSE(page["permissionCard"]->isVisible());
    EXPECT_FALSE(page["windowSwitch"]->property("selected").toBool());
    page.click("windowSwitch");
    EXPECT_TRUE(page["permissionCard"]->isVisible());
    EXPECT_FALSE(page["windowSwitch"]->property("selected").toBool());
    EXPECT_EQ(0, phone->asked);
    page.click("permissionButton");
    EXPECT_EQ(1, phone->asked);
    phone->allowed = true;
    display.setAppActive(true);
    EXPECT_FALSE(page["permissionCard"]->isVisible());
    EXPECT_TRUE(page["windowSwitch"]->property("selected").toBool());
    page.click("windowSwitch");
    EXPECT_FALSE(display.windowOn());
}

TEST_F(MobeatzBackgroundDisplayTest, PageIsPictured) {
    phone->allowed = false;
    display.switchWindow(true);
    Screenshot screenshot;
    EXPECT_TRUE(screenshot.save(QUrl("qrc:/mobeatz/qml/BackgroundPage.qml"), "neben-anderen-apps",
                                {{"background", QVariant::fromValue(&display)}}));
}
