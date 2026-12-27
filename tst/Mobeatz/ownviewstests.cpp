#include "Tools/testsettings.h"
#include "backup.h"
#include "bodydata.h"
#include "devices/bluetooth.h"
#include "mobeatzapp.h"
#include "shell.h"
#include "viewchecks.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <functional>

namespace {

/** The person makes the own list of views out of the designs: add, also twice, sort, hide, remove and undo. */
class MobeatzOwnViewsTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzOwnViews")};
    LiveState live;
    MobeatzOwnViewsTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        StaticTrainer trainer(150, 140, 60, 7);
        trainer.setSeconds(100);
        live.update(&trainer);
    }
    void set(const char *key, const QVariant &value) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/") + QLatin1String(key), value);
        settings.qsettings.sync();
    }
    QVariantMap properties() {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)}, {QStringLiteral("reducedMotion"), true}};
    }
    static bool shown(const Page &page, const char *name) { return page[name] && page[name]->isVisible(); }
    /** What the page lists from top to bottom: the names beside the switches. */
    static QStringList names(QQuickItem *page) {
        QMap<double, QString> places;
        const std::function<void(QQuickItem *)> collect = [&](QQuickItem *item) {
            if (item->objectName().startsWith("row_") && item->isVisible())
                places.insert(item->mapToScene(QPointF()).y(), item->property("name").toString());
            for (QQuickItem *child : item->childItems())
                collect(child);
        };
        collect(page);
        return places.values();
    }
    static QStringList names(const Page &page) { return names(page.item.data()); }
    /** Taps a part of the page, after the list was moved so far that it can be seen. */
    static void tap(Page &page, const char *name) {
        QTest::qWait(50);
        QQuickItem *list = page["viewList"], *item = page[name];
        ASSERT_TRUE(item) << name;
        const double top = item->mapToItem(qvariant_cast<QQuickItem *>(list->property("contentItem")), QPointF()).y();
        const double last = qMax(0.0, list->property("contentHeight").toDouble() - list->height());
        list->setProperty("contentY", qBound(0.0, top - list->height() / 2, last));
        QTest::qWait(50);
        page.click(name);
        QTest::qWait(50);
    }
    static void add(Page &page, const char *design) {
        page.click("addButton");
        QTest::qWait(50);
        QQuickItem *grid = page["designList"], *card = page[design];
        ASSERT_TRUE(grid && card) << design;
        const double last = qMax(0.0, grid->property("contentHeight").toDouble() - grid->height());
        const double top = card->mapToItem(qvariant_cast<QQuickItem *>(grid->property("contentItem")), QPointF()).y();
        grid->setProperty("contentY", qBound(0.0, top - 20, last));
        QTest::qWait(50);
        page.click(design);
        QTest::qWait(50);
    }
    /** Shows the view at this place of the wiping order, from 0. */
    static void go(Page &frame, int place) {
        frame["pages"]->setProperty("currentIndex", place);
        QTest::qWait(400);
    }
    static int count(const Page &frame) { return frame["pages"]->property("count").toInt(); }
    /** Opens the configuration as from "Mehr". */
    static void configure(Page &frame) {
        frame.clickMore("fieldsButton");
        QTest::qWait(50);
    }
};

/** Ids of all designs, from the list itself: a new one is checked, too. */
QStringList designs() {
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQuick 2.15\nimport \"qrc:/mobeatz/qml\"\nQtObject { property string all: ViewOrder.ids(ViewOrder.designs).join() }", QUrl());
    QScopedPointer<QObject> list(component.create());
    return list ? list->property("all").toString().split(',') : QStringList{component.errorString()};
}

const QStringList factory{"Landschaft", "Orbit", "Plakat", "Kern", "Gebirge", "Leiter", "Karte", "Cycling", "Comic", "Horizont"};

TEST_F(MobeatzOwnViewsTest, OffersEveryDesignWithNameAndPictureAndAddsItAtTheEnd) {
    for (const QSize &size : {landscape, portrait}) {
        settings.qsettings.clear();
        Page page("ViewsPage.qml", {}, size);
        QTest::qWait(50);
        ASSERT_EQ(factory, names(page));
        page.click("addButton");
        QTest::qWait(300);
        QStringList offered;
        for (const QString &design : designs()) {
            QQuickItem *card = page[qPrintable("design_" + design)];
            ASSERT_TRUE(card && card->isVisible()) << qPrintable(design);
            offered << card->property("text").toString();
            QQuickItem *picture = findItem(card, QStringLiteral("picture"));
            ASSERT_TRUE(picture);
            EXPECT_EQ(1, picture->property("status").toInt()) << qPrintable(design) << " has no picture"; // Image.Ready
        }
        EXPECT_EQ(factory, offered);
        page.click("closeGallery"); // nothing chosen
        QTest::qWait(50);
        EXPECT_EQ(factory, names(page));

        add(page, "design_poster");
        EXPECT_FALSE(shown(page, "designGallery"));
        EXPECT_EQ(factory + QStringList{"Plakat 2"}, names(page));
        add(page, "design_poster");
        EXPECT_EQ(factory + QStringList({"Plakat 2", "Plakat 3"}), names(page));
        Page again("ViewsPage.qml", {}, size); // it is stored
        QTest::qWait(50);
        EXPECT_EQ(factory + QStringList({"Plakat 2", "Plakat 3"}), names(again));
    }
}

TEST_F(MobeatzOwnViewsTest, EveryUseOfADesignHasItsOwnFieldsExtraFieldsAndEffect) {
    set("fields/poster/landscape", QStringLiteral("{\"value1\":\"averagePower\"}"));
    set("fields/poster/effect", false);
    set("view_order", QStringLiteral("poster,landscape,orbit,core,mountains,ladder,map,cycling,comic,horizont"));
    {
        Page page("ViewsPage.qml", {}, portrait);
        add(page, "design_poster");
    }
    {
        Page frame("LiveFrame.qml", properties(), landscape);
        go(frame, 0);
        EXPECT_EQ("averagePower", frame["field0"]->property("metricId").toString());
        const int last = count(frame) - 1;
        ASSERT_EQ(10, last);
        go(frame, last);
        ASSERT_TRUE(shown(frame, "posterView"));
        EXPECT_NE("averagePower", frame["field0"]->property("metricId").toString()) << "it comes as from the factory";
        configure(frame);
        EXPECT_EQ("Puls-Effekt: an", frame.text("effectButton"));
        frame.click("extraButton");
        QTest::qWait(50);
        frame.click("field0"); // both change their places
        frame.click("field1");
        frame.click("doneButton");
    }
    Page frame("LiveFrame.qml", properties(), landscape);
    go(frame, 10);
    EXPECT_EQ("cadence", frame["field0"]->property("metricId").toString());
    EXPECT_TRUE(shown(frame, "extraField1"));
    go(frame, 0); // the first one is as it was
    EXPECT_EQ("averagePower", frame["field0"]->property("metricId").toString());
    EXPECT_FALSE(shown(frame, "extraField1"));
    configure(frame);
    EXPECT_EQ("Puls-Effekt: aus", frame.text("effectButton"));

    Page upright("LiveFrame.qml", properties(), portrait); // the other orientation has its own
    go(upright, 9);
    EXPECT_NE("cadence", upright["field0"]->property("metricId").toString());
    EXPECT_FALSE(shown(upright, "extraField1"));
}

TEST_F(MobeatzOwnViewsTest, RemovesOneUseOfADesignAndKeepsTheOthersAsTheyAre) {
    set("view_order", QStringLiteral("landscape,poster,poster-2,orbit,poster-3,core,mountains,ladder,map,cycling,comic,horizont"));
    set("fields/poster-3/landscape", QStringLiteral("{\"value1\":\"averagePower\"}"));
    set("hidden_views", QStringLiteral("poster-2"));
    {
        Page page("ViewsPage.qml", {}, portrait);
        tap(page, "remove_poster");
        EXPECT_EQ(QStringList({"Landschaft", "Plakat 2", "Orbit", "Plakat 3", "Kern", "Gebirge", "Leiter", "Karte", "Cycling", "Comic", "Horizont"}), names(page));
        EXPECT_FALSE(page["shown_poster-2"]->property("checked").toBool());
        EXPECT_TRUE(page["shown_poster-3"]->property("checked").toBool());
        tap(page, "up_poster-3");
        EXPECT_EQ(QStringList({"Landschaft", "Plakat 2", "Plakat 3", "Orbit", "Kern", "Gebirge", "Leiter", "Karte", "Cycling", "Comic", "Horizont"}), names(page));
    }
    Page again("ViewsPage.qml", {}, portrait);
    EXPECT_EQ(QStringList({"Landschaft", "Plakat 2", "Plakat 3", "Orbit", "Kern", "Gebirge", "Leiter", "Karte", "Cycling", "Comic", "Horizont"}), names(again));
    Page frame("LiveFrame.qml", properties(), landscape);
    go(frame, 1); // the hidden one is left out
    EXPECT_EQ("poster-3", frame.item->property("currentView").toString());
    EXPECT_EQ("averagePower", frame["field0"]->property("metricId").toString());
}

TEST_F(MobeatzOwnViewsTest, UndoBringsTheViewBackWithPlaceFieldsAndSwitch) {
    const QString fields = QStringLiteral("{\"value1\":\"averagePower\"}");
    set("fields/orbit/landscape", fields);
    set("fields/orbit/portrait_extra", true);
    set("fields/orbit/effect", false);
    set("hidden_views", QStringLiteral("orbit,map"));
    for (const QSize &size : {landscape, portrait}) {
        Page page("ViewsPage.qml", {}, size);
        EXPECT_FALSE(shown(page, "undoBar"));
        tap(page, "remove_orbit");
        ASSERT_TRUE(shown(page, "undoBar"));
        EXPECT_EQ("Orbit entfernt.", page.text("undoText"));
        EXPECT_FALSE(names(page).contains("Orbit"));
        page.click("undoButton");
        QTest::qWait(50);
        EXPECT_FALSE(shown(page, "undoBar"));
        EXPECT_EQ(factory, names(page));
        EXPECT_FALSE(page["shown_orbit"]->property("checked").toBool()) << "it was hidden before";
        settings.qsettings.sync();
        EXPECT_EQ(fields, settings.qsettings.value("mobeatz/fields/orbit/landscape").toString());
        EXPECT_TRUE(settings.qsettings.value("mobeatz/fields/orbit/portrait_extra").toBool());
        EXPECT_FALSE(settings.qsettings.value("mobeatz/fields/orbit/effect").toBool());
    }
}

// A finger that taps twice takes the next one, too: it has moved to the same place
TEST_F(MobeatzOwnViewsTest, UndoGoesBackThroughAllThatWereRemoved) {
    set("fields/orbit/effect", false);
    Page page("ViewsPage.qml", {}, portrait);
    tap(page, "remove_orbit");
    tap(page, "remove_poster");
    tap(page, "undoButton");
    EXPECT_EQ("Orbit entfernt.", page.text("undoText"));
    EXPECT_TRUE(names(page).contains("Plakat"));
    tap(page, "undoButton");
    EXPECT_FALSE(shown(page, "undoBar"));
    EXPECT_EQ(factory, names(page));
    settings.qsettings.sync();
    EXPECT_FALSE(settings.qsettings.value("mobeatz/fields/orbit/effect").toBool());
}

// The next one of the same design would have its id
TEST_F(MobeatzOwnViewsTest, WhatWasRemovedDoesNotComeBackInTheNextViewOfTheDesign) {
    set("fields/orbit/landscape", QStringLiteral("{\"value1\":\"averagePower\"}"));
    set("fields/orbit/landscape_extra", true);
    set("fields/orbit/effect", false);
    {
        Page page("ViewsPage.qml", {}, portrait);
        tap(page, "remove_orbit");
        add(page, "design_orbit");
        EXPECT_FALSE(shown(page, "undoBar")); // else there would be two of the same
        EXPECT_EQ("Orbit", names(page).last());
        EXPECT_EQ(factory.size(), names(page).size());
    }
    Page frame("LiveFrame.qml", properties(), landscape);
    go(frame, count(frame) - 1);
    ASSERT_TRUE(shown(frame, "orbitView"));
    EXPECT_NE("averagePower", frame["field0"]->property("metricId").toString());
    EXPECT_FALSE(shown(frame, "extraField1"));
    configure(frame);
    EXPECT_EQ("Puls-Effekt: an", frame.text("effectButton"));
}

TEST_F(MobeatzOwnViewsTest, TheLastShownViewCannotBeRemoved) {
    set("hidden_views", QStringLiteral("landscape,orbit,poster,mountains,ladder,map,cycling,comic,horizont"));
    Page page("ViewsPage.qml", {}, portrait);
    EXPECT_FALSE(page["remove_core"]->isEnabled());
    tap(page, "remove_core");
    EXPECT_TRUE(names(page).contains("Kern"));
    tap(page, "remove_orbit"); // a hidden one can go
    EXPECT_FALSE(names(page).contains("Orbit"));
    tap(page, "shown_poster");
    EXPECT_TRUE(page["remove_core"]->isEnabled());
    tap(page, "remove_core");
    EXPECT_FALSE(names(page).contains("Kern"));
    EXPECT_FALSE(page["remove_poster"]->isEnabled());
}

// The settings of the version before know neither removed nor doubled views
TEST_F(MobeatzOwnViewsTest, KeepsOrderAndSwitchesOfTheVersionBefore) {
    set("view_order", QStringLiteral("map,poster,landscape,core,mountains,ladder")); // Orbit and Cycling came later
    set("hidden_views", QStringLiteral("core"));
    const QStringList before{"Karte", "Plakat", "Landschaft", "Kern", "Gebirge", "Leiter", "Orbit", "Cycling", "Comic", "Horizont"};
    {
        Page page("ViewsPage.qml", {}, portrait);
        EXPECT_EQ(before, names(page));
        EXPECT_FALSE(page["shown_core"]->property("checked").toBool());
        EXPECT_TRUE(page["shown_cycling"]->property("checked").toBool()); // a new design shows itself, at the end
        tap(page, "remove_cycling");
    }
    Page again("ViewsPage.qml", {}, portrait); // but only once
    EXPECT_EQ(before.mid(0, 7) + before.mid(8), names(again));
}

TEST_F(MobeatzOwnViewsTest, DamagedNamesOfViewsAreLeftOut) {
    set("view_order", QStringLiteral("poster-2,-,poster-1,poster-x,poster-02,gone-2,poster-2,-orbit,core-3,"));
    Page page("ViewsPage.qml", {}, portrait);
    EXPECT_EQ(QStringList({"Plakat 2", "Kern 3", "Landschaft", "Plakat", "Kern", "Gebirge", "Leiter", "Karte", "Cycling", "Comic", "Horizont"}), names(page));
}

TEST_F(MobeatzOwnViewsTest, TheBackButtonLeavesTheDesignsFirst) {
    Page page("ViewsPage.qml", {}, portrait);
    page.click("addButton");
    QTest::qWait(50);
    ASSERT_TRUE(shown(page, "designGallery"));
    QTest::keyClick(&page.window, Qt::Key_Back);
    EXPECT_FALSE(shown(page, "designGallery"));
    QVariant handled;
    QMetaObject::invokeMethod(page.item.data(), "goBack", Q_RETURN_ARG(QVariant, handled));
    EXPECT_FALSE(handled.toBool()); // the next one closes the page
}

// From "Mehr" in the running training to the new view, and nothing of the training is lost
TEST_F(MobeatzOwnViewsTest, WorksDuringTheTrainingWhichGoesOn) {
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    manager.homeformLoaded = true;
    MobeatzApp app(&manager);
    app.functions()->skip();
    for (const QSize &size : {landscape, portrait}) {
        Shell shell(app, size);
        if (!app.live()->running())
            shell.click("simulationButton");
        ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running() && app.live()->seconds() >= 1; }, 5000));
        const int before = app.live()->seconds();
        const int views = shell["pages"]->property("count").toInt();
        shell.click("moreButton");
        shell.click("viewsButton");
        ASSERT_TRUE(QTest::qWaitFor([&] { return shell["viewsPage"] != nullptr; }, 1000));
        shell.click("addButton");
        shell.click("design_landscape");
        EXPECT_TRUE(QTest::qWaitFor([&] { return app.live()->seconds() >= before + 2; }, 4000));
        EXPECT_TRUE(app.live()->running());
        EXPECT_FALSE(shell["designGallery"]);
        shell.click("doneButton");
        ASSERT_TRUE(QTest::qWaitFor([&] { return shell["pages"] != nullptr; }, 1000));
        EXPECT_EQ(views + 1, shell["pages"]->property("count").toInt());
        EXPECT_TRUE(app.live()->running());
        EXPECT_GE(app.live()->seconds(), before + 2);
    }
    app.stopSimulation();
}

// A backup brings the views as they were then, with nothing in between from the views of today
TEST_F(MobeatzOwnViewsTest, ABackupBringsBackTheViewsOfItsTime) {
    { Page page("ViewsPage.qml", {}, portrait); }
    settings.qsettings.sync();
    ASSERT_TRUE(settings.qsettings.contains("mobeatz/view_order")) << "so every backup has it, also with nothing sorted";
    const auto restore = [this](const QJsonObject &backup) {
        settings.qsettings.setValue("mobeatz/backup_pending", QString::fromUtf8(QJsonDocument(backup).toJson()));
        settings.qsettings.sync();
        Backup::applySettings(); // the next start of the app
        settings.qsettings.sync();
    };
    const QString today = QStringLiteral("{\"value1\":\"averagePower\"}"), then = QStringLiteral("{\"value1\":\"speed\"}");
    const auto changeAll = [&] {
        set("view_order", QStringLiteral("orbit-2,orbit,core,-poster,-landscape,-mountains,-ladder,-map,-cycling,-comic,-horizont"));
        set("hidden_views", QStringLiteral("orbit"));
        set("fields/orbit-2/landscape", today);
        set("fields/orbit/effect", false);
        set("fields/core/portrait_extra", true);
    };
    changeAll();
    restore({{"mobeatz/view_order", "poster,landscape,orbit,orbit-2,core,mountains,ladder,map,cycling,comic,horizont"},
             {"mobeatz/hidden_views", "map"}, {"mobeatz/fields/orbit/landscape", then}});
    {
        Page page("ViewsPage.qml", {}, portrait);
        EXPECT_EQ(QStringList({"Plakat", "Landschaft", "Orbit", "Orbit 2", "Kern", "Gebirge", "Leiter", "Karte", "Cycling", "Comic", "Horizont"}), names(page));
        EXPECT_TRUE(page["shown_orbit"]->property("checked").toBool());
        EXPECT_FALSE(page["shown_map"]->property("checked").toBool());
    }
    EXPECT_EQ(then, settings.qsettings.value("mobeatz/fields/orbit/landscape").toString());
    EXPECT_EQ(QStringList{"mobeatz/fields/orbit/landscape"}, settings.qsettings.allKeys().filter("mobeatz/fields/").filter("orbit"));

    changeAll(); // a backup of the version before, never sorted: empty texts
    restore({{"mobeatz/view_order", ""}, {"mobeatz/hidden_views", ""}});
    {
        Page page("ViewsPage.qml", {}, portrait);
        EXPECT_EQ(factory, names(page));
    }

    changeAll(); // settings without any views leave them alone
    restore({{"mobeatz/age", 41}});
    Page page("ViewsPage.qml", {}, portrait);
    EXPECT_EQ(QStringList({"Orbit 2", "Orbit", "Kern"}), names(page));
    EXPECT_EQ(today, settings.qsettings.value("mobeatz/fields/orbit-2/landscape").toString());
}

TEST_F(MobeatzOwnViewsTest, Screenshots) {
    set("view_order", QStringLiteral("landscape,poster,orbit,poster-2,core,mountains,ladder,map,cycling,comic,horizont"));
    set("hidden_views", QStringLiteral("core"));
    const char *folder = std::getenv("MOBEATZ_SHOTS");
    for (const QSize &size : {landscape, portrait}) {
        const auto shoot = [&](Page &page, const char *name) {
            QTest::qWait(300);
            if (folder)
                EXPECT_TRUE(page.window.grabWindow().save(QDir(folder).filePath(
                    QStringLiteral("%1-%2.png").arg(QLatin1String(name), size.width() > size.height() ? "quer" : "hochkant"))));
        };
        Page page("ViewsPage.qml", {{QStringLiteral("insetTop"), size.width() > size.height() ? 24 : 52}, {QStringLiteral("insetBottom"), 24}}, size);
        shoot(page, "meine-ansichten");
        page.click("addButton");
        shoot(page, "ansicht-hinzufuegen");
        page.click("closeGallery");
        tap(page, "remove_poster");
        shoot(page, "ansicht-entfernt");
        page.click("undoButton");
        QTest::qWait(50);
        tap(page, "remove_cycling");
        shoot(page, "cycling-entfernt");
        page.click("undoButton");
    }
}

// The pictures of the gallery in src/mobeatz/previews come from here, out of the views themselves
TEST_F(MobeatzOwnViewsTest, PicturesOfTheDesigns) {
    BodyData().saveFtp(QStringLiteral("200"));
    LiveState training;
    fakeelliptical device(false, false, true);
    train(training, device, 700);
    device.setProperty(LiveState::simulatedProperty, false); // without the hint
    training.update(&device);
    for (const QString &design : designs()) {
        set("last_view", design);
        const QImage picture = Screenshot().render(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")), Screenshot::Landscape,
                                                   {{QStringLiteral("live"), QVariant::fromValue(&training)}});
        ASSERT_FALSE(picture.isNull()) << qPrintable(design);
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            picture.scaledToWidth(476, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB888)
                .save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS")).filePath("preview-" + design + ".png"));
    }
}

} // namespace
