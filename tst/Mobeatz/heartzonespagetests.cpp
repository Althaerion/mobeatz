#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "mobeatzapp.h"
#include "screenshot.h"
#include "shell.h"

#include <QQuickItem>
#include <QTest>
#include <gtest/gtest.h>

class MobeatzHeartZonesPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzHeartZonesPage")};
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    MobeatzHeartZonesPageTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        manager.homeformLoaded = true;
    }
};

TEST_F(MobeatzHeartZonesPageTest, TakesTheOwnValuesAndShowsTheZones) {
    MobeatzApp app(&manager);
    Shell page(app, QSize(952, 427));
    EXPECT_FALSE(page["heartZonesPage"]);
    page.click("menuButton");
    page.click("menu_zones");
    ASSERT_TRUE(page["heartZonesPage"]);
    EXPECT_EQ(QStringLiteral("35"), page.text("ageField"));
    EXPECT_EQ(QString(), page.text("restingField"));
    EXPECT_EQ(QStringLiteral("Maximalpuls 184, geschätzt aus dem Alter"), page.text("maximumText"));

    page.type("ageField", QStringLiteral("40"));
    page.type("restingField", QStringLiteral("58"));
    page.type("maximumField", QStringLiteral("182"));
    page.click("saveButton");
    EXPECT_EQ(QStringLiteral("ab 120 bpm"), page.text("limit1"));
    EXPECT_EQ(QStringLiteral("ab 170 bpm"), page.text("limit5"));
    EXPECT_EQ(QStringLiteral("Maximalpuls 182"), page.text("maximumText"));
    EXPECT_FALSE(page["resetButton"]->isVisible());

    page.click("higher2");
    EXPECT_EQ(QStringLiteral("ab 133 bpm"), page.text("limit2"));
    page.click("lower3");
    EXPECT_EQ(QStringLiteral("ab 144 bpm"), page.text("limit3"));
    page.click("resetButton");
    EXPECT_EQ(QStringLiteral("ab 132 bpm"), page.text("limit2"));

    page.click("doneButton");
    EXPECT_TRUE(QTest::qWaitFor([&] { return !page["heartZonesPage"]; }, 1000));
}

TEST_F(MobeatzHeartZonesPageTest, ExplainsNonsenseAndStaysOpen) {
    MobeatzApp app(&manager);
    Shell page(app, QSize(427, 952));
    page.click("menuButton");
    page.click("menu_zones");
    page.type("restingField", QStringLiteral("110"));
    page.type("maximumField", QStringLiteral("105"));
    page.click("doneButton");
    ASSERT_TRUE(page["heartZonesPage"]);
    EXPECT_EQ(QStringLiteral("Der Ruhepuls (110) muss deutlich unter dem Maximalpuls (105) liegen."),
              page.text("errorText"));
}

TEST_F(MobeatzHeartZonesPageTest, IsPictured) {
    MobeatzApp app(&manager);
    ASSERT_EQ(QString(), app.zones()->save("40", "58", ""));
    app.zones()->moveLimit(2, app.zones()->limits().at(1).toInt() + 2);
    Screenshot screenshot;
    EXPECT_TRUE(screenshot.save(QUrl(QStringLiteral("qrc:/mobeatz/qml/HeartZonesPage.qml")), "pulszonen",
                                {{QStringLiteral("zones"), QVariant::fromValue(app.zones())}}));
}
