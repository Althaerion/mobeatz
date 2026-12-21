#include "Tools/testsettings.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "livestate.h"
#include "page.h"
#include "screenshot.h"
#include "statictrainer.h"

#include <QFontInfo>

// Display fields of the views: long press, swap, assign, reset. Tested with the landscape in its frame
class MobeatzFieldTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzFields")};
    LiveState live;
    MobeatzFieldTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        fakeelliptical device(false, false, true);
        for (int i = 0; i < 400; i++) {
            device.advance(1);
            live.update(&device);
        }
    }

    QVariantMap properties() {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)}, {QStringLiteral("reducedMotion"), true}};
    }
    static QPoint center(const Page &page, const char *name) {
        QQuickItem *item = page[name];
        return item ? item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint() : QPoint();
    }
    /** Holds the finger on an item, moves it by the given distance while holding. */
    static void hold(Page &page, const char *name, const QPoint &moved = QPoint()) {
        const QPoint start = center(page, name);
        QTest::mousePress(&page.window, Qt::LeftButton, Qt::NoModifier, start);
        for (int i = 1; i <= 5 && !moved.isNull(); i++)
            QTest::mouseMove(&page.window, start + moved * i / 5);
        QTest::qWait(1000);
        QTest::mouseRelease(&page.window, Qt::LeftButton, Qt::NoModifier, start + moved);
        QTest::qWait(50);
    }
    static bool configuring(const Page &page) {
        QQuickItem *done = page["doneButton"];
        return done && done->isVisible();
    }
    static QString metricOf(const Page &page, const char *field) {
        QQuickItem *item = page[field];
        return item ? item->property("metricId").toString() : QStringLiteral("not found");
    }
};

TEST_F(MobeatzFieldTest, OnlyALongPressOpensTheConfiguration) {
    Page page("LiveFrame.qml", properties(), landscape);
    page.click("field0");
    QTest::qWait(50);
    EXPECT_FALSE(configuring(page));
    hold(page, "field0", QPoint(60, 0)); // still inside of the field
    EXPECT_FALSE(configuring(page));
    hold(page, "field0", QPoint(0, -30));
    EXPECT_FALSE(configuring(page));

    hold(page, "field0");
    EXPECT_TRUE(configuring(page));
    EXPECT_FALSE(page["controls"]->isVisible());
    page.click("doneButton");
    EXPECT_FALSE(configuring(page));
    EXPECT_TRUE(page["controls"]->isVisible());
    EXPECT_EQ(QStringLiteral("cadence"), metricOf(page, "field0"));
}
