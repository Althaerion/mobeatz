#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "mobeatzapp.h"
#include "page.h"
#include "screenshot.h"

// Wiping between the views, their order and which of them are shown
class MobeatzViewOrderTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzViewOrder")};
    LiveState live;
    MobeatzViewOrderTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        startWithThreeViews();
        fakeelliptical device(false, false, true);
        for (int i = 0; i < 400; i++) {
            device.advance(1);
            live.update(&device);
        }
    }

    /** The tests know landscape, poster and core. The others would lie in between. */
    void startWithThreeViews() {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/view_order"), QStringLiteral("landscape,poster,core"));
        settings.qsettings.setValue(QStringLiteral("mobeatz/hidden_views"), QStringLiteral("orbit,mountains,ladder,map,cycling,comic,horizont"));
        settings.qsettings.sync();
    }
    QVariantMap properties() { return {{QStringLiteral("live"), QVariant::fromValue(&live)}}; }
    /** Ids of the first three views in the order of the page. */
    static QStringList rows(const Page &page) {
        QMap<double, QString> places;
        for (const char *id : {"landscape", "poster", "core"}) {
            if (QQuickItem *row = page[(QByteArray("row_") + id).constData()])
                places.insert(row->mapToScene(QPointF()).y(), QLatin1String(id));
        }
        return places.values();
    }
    static QString current(const Page &page) { return page.item->property("currentView").toString(); }
    static void wipe(Page &page, const QPoint &from, const QPoint &to) {
        QTest::mousePress(&page.window, Qt::LeftButton, Qt::NoModifier, from);
        for (int i = 1; i <= 25; i++) {
            QTest::mouseMove(&page.window, from + (to - from) * i / 25);
            QTest::qWait(8);
        }
        QTest::mouseRelease(&page.window, Qt::LeftButton, Qt::NoModifier, to);
        QTest::qWait(700);
    }
};

TEST_F(MobeatzViewOrderTest, WipesFromLandscapeToPosterToCoreAndBack) {
    for (const QSize &size : {landscape, portrait}) {
        startWithThreeViews();
        Page page("LiveFrame.qml", properties(), size);
        const QPoint right(size.width() - 60, size.height() / 2), left(60, size.height() / 2);
        EXPECT_EQ(QStringLiteral("landscape"), current(page));
        wipe(page, right, left);
        EXPECT_EQ(QStringLiteral("poster"), current(page));
        EXPECT_TRUE(page["posterView"]);
        EXPECT_FALSE(page["landscapeView"]); // only the visible view exists
        wipe(page, right, left);
        EXPECT_EQ(QStringLiteral("core"), current(page));
        EXPECT_TRUE(page["coreView"]);
        wipe(page, left, right);
        EXPECT_EQ(QStringLiteral("poster"), current(page));
    }
}

TEST_F(MobeatzViewOrderTest, WipingOverAFieldDoesNotOpenItsConfiguration) {
    Page page("LiveFrame.qml", properties(), landscape);
    QQuickItem *field = page["field2"];
    const QPoint start = field->mapToScene(QPointF(field->width() / 2, 20)).toPoint();
    wipe(page, start, start - QPoint(500, 0));
    EXPECT_EQ(QStringLiteral("poster"), current(page));
    EXPECT_FALSE(page["fieldPanel"]->isVisible());
}

TEST_F(MobeatzViewOrderTest, ALongPressDoesNotWipeEvenWhenTheFingerThenMoves) {
    Page page("LiveFrame.qml", properties(), landscape);
    QQuickItem *field = page["field2"];
    const QPoint start = field->mapToScene(QPointF(field->width() / 2, 20)).toPoint();
    QTest::mousePress(&page.window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::qWait(1000);
    for (int x = 20; x <= 500; x += 20) {
        QTest::mouseMove(&page.window, start - QPoint(x, 0));
        QTest::qWait(8);
    }
    QTest::mouseRelease(&page.window, Qt::LeftButton, Qt::NoModifier, start - QPoint(500, 0));
    QTest::qWait(500);
    EXPECT_EQ(QStringLiteral("landscape"), current(page));
    EXPECT_TRUE(page["fieldPanel"]->isVisible());
}

// Android takes a finger that comes in over the edge for its back gesture. The view must not move along
TEST_F(MobeatzViewOrderTest, AFingerFromTheEdgeOfTheScreenDoesNotWipe) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("poster"));
    settings.qsettings.sync();
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", properties(), size);
        const int y = size.height() / 2, width = size.width();
        ASSERT_EQ(QStringLiteral("poster"), current(page));
        wipe(page, QPoint(5, y), QPoint(width - 60, y));
        EXPECT_EQ(QStringLiteral("poster"), current(page));
        wipe(page, QPoint(width - 5, y), QPoint(60, y));
        EXPECT_EQ(QStringLiteral("poster"), current(page));
        wipe(page, QPoint(60, y), QPoint(width - 60, y)); // and the next finger does
        EXPECT_EQ(QStringLiteral("landscape"), current(page));
        wipe(page, QPoint(width - 60, y), QPoint(60, y));
    }
}

TEST_F(MobeatzViewOrderTest, TheTimeAxisButtonOnlyShowsWhereThereIsOne) {
    Page page("LiveFrame.qml", properties(), landscape);
    page.click("moreButton");
    EXPECT_TRUE(page["timeWindow300"]->isVisible());
    page.click("timeWindow300");
    wipe(page, QPoint(800, 200), QPoint(100, 200));
    page.click("moreButton");
    EXPECT_FALSE(page["timeWindow300"]->isVisible());
    EXPECT_TRUE(page["devicesButton"]->isVisible());
}

TEST_F(MobeatzViewOrderTest, SortsTheViewsAndRemembersIt) {
    {
        Page page("ViewsPage.qml", {}, portrait);
        ASSERT_EQ(QStringList({"landscape", "poster", "core"}), rows(page));
        EXPECT_FALSE(page["up_landscape"]->isEnabled()); // is the first
        page.click("up_core");
        QTest::qWait(50);
        page.click("down_landscape");
        QTest::qWait(50);
        EXPECT_EQ(QStringList({"core", "landscape", "poster"}), rows(page));
    }
    settings.qsettings.sync();
    Page again("ViewsPage.qml", {}, portrait);
    EXPECT_EQ(QStringList({"core", "landscape", "poster"}), rows(again));

    settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("core"));
    settings.qsettings.sync();
    Page frame("LiveFrame.qml", properties(), portrait);
    ASSERT_EQ(QStringLiteral("core"), current(frame));
    wipe(frame, QPoint(360, 400), QPoint(60, 400));
    EXPECT_EQ(QStringLiteral("landscape"), current(frame));
}

TEST_F(MobeatzViewOrderTest, LeavesHiddenViewsOut) {
    {
        Page page("ViewsPage.qml", {}, landscape);
        page.click("shown_poster");
        EXPECT_FALSE(page["shown_poster"]->property("checked").toBool());
    }
    settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("poster"));
    settings.qsettings.sync();
    Page frame("LiveFrame.qml", properties(), landscape);
    EXPECT_EQ(QStringLiteral("landscape"), current(frame)); // the last one is hidden now
    wipe(frame, QPoint(800, 200), QPoint(100, 200));
    EXPECT_EQ(QStringLiteral("core"), current(frame));
}

TEST_F(MobeatzViewOrderTest, OneViewAlwaysStaysVisible) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/hidden_views"),
                                QStringLiteral("landscape,poster,orbit,mountains,ladder,map,cycling,comic,horizont"));
    settings.qsettings.sync();
    {
        Page page("ViewsPage.qml", {}, landscape);
        EXPECT_FALSE(page["shown_core"]->isEnabled());
        page.click("shown_core");
        EXPECT_TRUE(page["shown_core"]->property("checked").toBool());
        page.click("shown_poster");
        EXPECT_TRUE(page["shown_core"]->isEnabled());
        page.click("shown_core");
        EXPECT_FALSE(page["shown_core"]->property("checked").toBool());
        EXPECT_FALSE(page["shown_poster"]->isEnabled());
    }
    // Damaged settings: everything hidden, unknown and doubled names
    settings.qsettings.setValue(QStringLiteral("mobeatz/hidden_views"),
                                QStringLiteral("landscape,poster,core,orbit,mountains,ladder,map,cycling,comic,horizont"));
    settings.qsettings.setValue(QStringLiteral("mobeatz/view_order"), QStringLiteral("gone,core,core,,poster"));
    settings.qsettings.sync();
    Page frame("LiveFrame.qml", properties(), landscape);
    EXPECT_GE(frame["pages"]->property("count").toInt(), 3);
    Page page("ViewsPage.qml", {}, landscape);
    EXPECT_EQ(QStringList({"core", "poster", "landscape"}), rows(page));
}

TEST_F(MobeatzViewOrderTest, OpensFromTheStartPageAndClosesWithTheBackKey) {
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    manager.homeformLoaded = true;
    MobeatzApp app(&manager);
    for (const QSize &size : {landscape, portrait}) {
        Page page("MobeatzShell.qml",
                  {{QStringLiteral("app"), QVariant::fromValue(&app)}, {QStringLiteral("insetLeft"), 48}}, size);
        const auto box = [&](const char *name) {
            QQuickItem *item = page[name];
            return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        };
        EXPECT_FALSE(box("menuButton").intersects(box("card"))) << size.width();
        page.click("menuButton");
        QTest::qWait(50); // the menu has its layout
        page.click("menu_views");
        ASSERT_TRUE(page["viewsPage"]);
        page.click("doneButton");
        EXPECT_TRUE(QTest::qWaitFor([&] { return !page["viewsPage"]; }, 1000));
        page.click("menuButton");
        QTest::qWait(50); // the menu has its layout
        page.click("menu_views");
        ASSERT_TRUE(page["viewsPage"]);
        QTest::keyClick(&page.window, Qt::Key_Back);
        EXPECT_TRUE(QTest::qWaitFor([&] { return !page["viewsPage"]; }, 1000));
    }
}

TEST_F(MobeatzViewOrderTest, ScreenshotOfThePage) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/hidden_views"), QStringLiteral("poster"));
    settings.qsettings.remove(QStringLiteral("mobeatz/view_order"));
    settings.qsettings.sync();
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/ViewsPage.qml")), QStringLiteral("ansichten"), {}));
}
