#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "finditem.h"
#include "mobeatzapp.h"
#include "screenshot.h"

#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <gtest/gtest.h>

namespace {

/** The start page of Mobeatz in a window. */
class Shell {
  public:
    Shell(MobeatzApp &app, const QSize &size) {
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
    QString text(const char *name) const {
        QQuickItem *found = (*this)[name];
        return found ? found->property("text").toString() : QStringLiteral("not found");
    }
    void click(const char *name) {
        QTest::qWait(50); // the layout has settled
        QQuickItem *target = (*this)[name];
        ASSERT_TRUE(target && target->isVisible()) << name;
        const QPointF center = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
        ASSERT_TRUE(QRectF(0, 0, window.width(), window.height()).contains(center)) << name << " is off the screen";
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
    }
    void type(const char *name, const QString &text) { (*this)[name]->setProperty("text", text); }

    QQmlEngine engine;
    QQuickWindow window;
    QScopedPointer<QQuickItem> item;
};

} // namespace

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
    page.click("zonesButton");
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
    page.click("zonesButton");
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
