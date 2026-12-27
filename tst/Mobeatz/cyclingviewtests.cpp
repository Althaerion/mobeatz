#include "Tools/testsettings.h"
#include "bikeride.h"
#include "bodydata.h"
#include "devices/bluetooth.h"
#include "mobeatzapp.h"
#include "shell.h"
#include "viewchecks.h"

namespace {

/** The view Cycling: colors, their targets, the missing FTP, and how it comes by itself. */
class MobeatzCyclingViewTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzCyclingView")};
    bluetooth manager{false, QString(), true, true, 200, true, false, 4, 1.0, false};
    LiveState live;
    MobeatzCyclingViewTest() {
        settings.qsettings.clear();
        settings.qsettings.setValue(HeartZones::restingKey, 58);
        settings.qsettings.setValue(HeartZones::maximumKey, 182);
        showView("cycling");
        settings.activate();
        manager.homeformLoaded = true;
    }
    void showView(const char *id) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(id));
        settings.qsettings.sync();
    }
    static void enter(const char *ftp) { ASSERT_EQ(QString(), BodyData().saveFtp(QLatin1String(ftp))); }
    void ride(double power, double heart = 140) {
        StaticTrainer trainer(power, heart, 86, 34);
        trainer.setSeconds(1234);
        live.update(&trainer);
    }
    QVariantMap properties() {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)}, {QStringLiteral("reducedMotion"), true}};
    }
    static bool shown(const Page &page, const char *name) { return page[name] && page[name]->isVisible(); }
    static bool shows(const Shell &shell, const char *name) {
        return QTest::qWaitFor([&] { return shell[name] && shell[name]->isVisible(); }, 3000);
    }
    static bool gone(const Shell &shell, const char *name) {
        return QTest::qWaitFor([&] { return !shell[name] || !shell[name]->isVisible(); }, 3000);
    }
    void setViews(const char *order, const char *hidden = "") {
        settings.qsettings.setValue(QStringLiteral("mobeatz/view_order"), QLatin1String(order));
        settings.qsettings.setValue(QStringLiteral("mobeatz/hidden_views"), QLatin1String(hidden));
        settings.qsettings.sync();
    }
    static QString current(const Shell &shell) {
        QQuickItem *pages = shell["pages"];
        return pages ? pages->parentItem()->property("currentView").toString() : QStringLiteral("no view");
    }
    static int count(const Shell &shell) { return shell["pages"] ? shell["pages"]->property("count").toInt() : 0; }
    static void openViews(Shell &shell) {
        QMetaObject::invokeMethod(shell.item.data(), "openPage", Q_ARG(QVariant, QStringLiteral("ViewsPage.qml")));
        ASSERT_TRUE(shows(shell, "viewsPage"));
    }
    static void wipe(Shell &shell) { // to the view before
        const QPoint from(200, 300), to(800, 300);
        QTest::mousePress(&shell.window, Qt::LeftButton, Qt::NoModifier, from);
        for (int i = 1; i <= 25; i++) {
            QTest::mouseMove(&shell.window, from + (to - from) * i / 25);
            QTest::qWait(8);
        }
        QTest::mouseRelease(&shell.window, Qt::LeftButton, Qt::NoModifier, to);
        QTest::qWait(700);
    }
};

TEST_F(MobeatzCyclingViewTest, ShowsTheColorThePowerAndTheRangesInWatts) {
    enter("200");
    ride(165);
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(&live)}}, size); // stands there at once
        EXPECT_EQ("Grün", page.text("zoneName"));
        EXPECT_EQ("165", page.text("field0"));
        EXPECT_EQ("86", page.text("field1"));
        EXPECT_EQ("34", page.text("field2"));
        EXPECT_EQ("bis 111", page.text("watts1"));
        EXPECT_EQ("112–151", page.text("watts2"));
        EXPECT_EQ("ab 212", page.text("watts5"));
        EXPECT_FALSE(shown(page, "ftpMissing"));
        const QRectF color = boxOf(page["color3"]), pointer = boxOf(page["pointer"]);
        EXPECT_TRUE(pointer.center().x() > color.left() && pointer.center().x() < color.right());
        EXPECT_GE(pointer.top(), color.bottom());
    }
}

TEST_F(MobeatzCyclingViewTest, ATapOnAColorSetsItsTarget) {
    enter("200");
    ride(100);
    for (const QSize &size : {landscape, portrait}) {
        live.cycling()->trainingFinished();
        Page page("LiveFrame.qml", properties(), size);
        QTest::qWait(50);
        EXPECT_EQ("Tippe eine Farbe an, sie wird dein Ziel.", page.text("targetText"));
        page.click("color2");
        EXPECT_EQ("Ziel 131 W, Blau Mitte", page.text("targetText"));
        EXPECT_TRUE(shown(page, "targetMark2"));
        const double middle = page["targetMark2"]->x();
        page.click("color2");
        EXPECT_EQ("Ziel 144 W, Blau oben", page.text("targetText"));
        EXPECT_GT(page["targetMark2"]->x(), middle);
        page.click("color2");
        EXPECT_EQ("Ziel 118 W, Blau unten", page.text("targetText"));
        EXPECT_LT(page["targetMark2"]->x(), middle);
        page.click("color5");
        EXPECT_EQ("Ziel 224 W, Rot", page.text("targetText"));
        EXPECT_FALSE(shown(page, "targetMark2"));
        page.click("color1");
        EXPECT_EQ("Ziel 100 W, Weiß", page.text("targetText"));
    }
}

class MobeatzCyclingSuggestionTest : public BikeRide {
  protected:
    MobeatzCyclingSuggestionTest() {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("cycling"));
        settings.qsettings.setValue(HeartZones::restingKey, 58);
        settings.qsettings.setValue(HeartZones::maximumKey, 182);
        switchOn("musicBeat", true);
        ride(1);
    }
    void tapMusic(double bpm) {
        double clock = 1000;
        live.musicBeat()->setClock([&clock] { return clock; });
        live.musicBeat()->update(live, &bike);
        for (int i = 0; i < 6; i++, clock += 60 / bpm)
            live.musicBeat()->tap();
        live.musicBeat()->setClock(&MusicBeat::clock);
    }
    void assignLevelField(const char *metric) {
        for (const char *orientation : {"landscape", "portrait"})
            settings.qsettings.setValue(QStringLiteral("mobeatz/fields/cycling/") + QLatin1String(orientation),
                                        QStringLiteral("{\"resistance\":\"%1\"}").arg(QLatin1String(metric)));
        settings.qsettings.sync();
    }
    static QString label(const Page &page, const char *field) {
        QQuickItem *text = findItem(page[field], QStringLiteral("label"));
        return text->isVisible() ? text->property("text").toString() : QStringLiteral("hidden");
    }
    QVariantMap properties() {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)}, {QStringLiteral("reducedMotion"), true}};
    }
};

TEST_F(MobeatzCyclingSuggestionTest, StandsWithTheLevel) {
    for (const QSize &size : {landscape, portrait}) {
        tick(live, nullptr); // stores
        settings.qsettings.remove(QStringLiteral("mobeatz/bike_model"));
        settings.qsettings.sync();
        live.cycling()->trainingFinished();
        ride(5, 30, 85);
        Page page("LiveFrame.qml", properties(), size);
        EXPECT_EQ("Stufe", label(page, "field2"));
        page.click("color4"); // 196 W
        ride(1);
        EXPECT_EQ("30", page.text("field2"));
        EXPECT_EQ("Stufe, lernt noch", label(page, "field2")) << "no level beside it";
        EXPECT_EQ("Ziel 196 W, Gelb Mitte", page.text("targetText"));
        learn();
        ride(6, 36, 85);
        const int level = suggestion.targetLevel();
        ASSERT_GT(level, 36);
        EXPECT_EQ(QStringLiteral("Zielstufe %1, noch +%2").arg(level).arg(level - 36), label(page, "field2"));
        EXPECT_EQ("UPM", label(page, "field1"));
        assignLevelField("averagePower");
        Page other("LiveFrame.qml", properties(), size);
        EXPECT_EQ("Ø Watt", label(other, "field2"));
        EXPECT_EQ(QStringLiteral("Ziel 196 W, Gelb Mitte, Zielstufe %1, noch +%2").arg(level).arg(level - 36), other.text("targetText"));
        assignLevelField("");
    }
}

TEST_F(MobeatzCyclingSuggestionTest, SaysWhichCadenceOfTheMusicItIsFor) {
    learn();
    live.cycling()->choose(3);
    ride(6, 28, 80);
    Page page("LiveFrame.qml", properties(), landscape);
    EXPECT_EQ("UPM", label(page, "field1"));
    tapMusic(170);
    ride(1);
    EXPECT_EQ("UPM, Takt 85", label(page, "field1"));
}

TEST_F(MobeatzCyclingSuggestionTest, IsReadable) {
    live.cycling()->choose(4);
    learn();
    tapMusic(170);
    ride(1);
    for (const auto &[extra, size] : QVector<std::pair<bool, QSize>>{{false, landscape}, {false, portrait}, {true, landscape}, {true, portrait}}) {
        switchExtraFields(settings.qsettings, extra);
        Page page("LiveFrame.qml", properties(), size);
        for (const char *field : {"field1", "field2"}) {
            QQuickItem *text = findItem(page[field], QStringLiteral("label"));
            text->setProperty("text", field == QLatin1String("field2") ? QStringLiteral("Zielstufe 100, noch +88") : QStringLiteral("UPM, Takt 110"));
            QTest::qWait(50);
            EXPECT_FALSE(text->property("truncated").toBool()) << field;
            EXPECT_GE(text->property("fontInfo").value<QJSValue>().property(QStringLiteral("pixelSize")).toInt(), 16) << field;
            for (const char *other : {"block", "pulse", "field1", "field2"})
                if (qstrcmp(field, other) != 0)
                    EXPECT_FALSE(boxOf(page[field]).intersects(boxOf(page[other]))) << field << " over " << other << ", width " << size.width();
        }
        if (extra)
            EXPECT_GE(boxOf(page["extraField1"]).top(), boxOf(page["field2"]).bottom());
    }
}

TEST_F(MobeatzCyclingSuggestionTest, Screenshots) {
    live.cycling()->choose(4);
    ride(5, 30, 85);
    EXPECT_TRUE(shoot(live, "vorschlag-lernt"));
    learn();
    tapMusic(170);
    ride(6, 36, 82);
    EXPECT_TRUE(shoot(live, "vorschlag-noch"));
    ride(3, suggestion.targetLevel(), 85);
    EXPECT_TRUE(shoot(live, "vorschlag-passt"));
    switchExtraFields(settings.qsettings, true);
    ride(3, 36, 85);
    EXPECT_TRUE(shoot(live, "vorschlag-zusatzfelder"));
    switchExtraFields(settings.qsettings, false);
    assignLevelField("averagePower");
    EXPECT_TRUE(shoot(live, "vorschlag-anderes-feld"));
}

TEST_F(MobeatzCyclingViewTest, ShowsNoSpeedByItself) {
    enter("200");
    ride(150);
    switchExtraFields(settings.qsettings, true);
    Page page("LiveFrame.qml", properties(), landscape);
    for (const char *field : {"fieldTime", "field0", "field1", "field2", "extraField1", "extraField2"}) {
        const QString metric = page[field]->property("metricId").toString();
        EXPECT_FALSE(metric == "speed" || metric == "averageSpeed" || metric == "pace") << field;
    }
}

TEST_F(MobeatzCyclingViewTest, KeepsItsPartsApartWithTheColors) {
    enter("200");
    expectPartsApart({"badge", "pauseButton", "moreButton", "fieldTime", "field0", "field1", "field2", "pulse",
                      "color1", "color2", "color3", "color4", "color5", "zoneName", "targetText"});
    expectTheBadgeMovesNothing({"fieldTime", "field0", "field1", "field2", "pulse", "color1", "color5"});
    expectEveryMetricFits({"fieldTime", "field0", "field1", "field2"});
}

// The glow follows the pulse and not the color of the power
// Also on small phones, there beside the bar of the resistance
TEST_F(MobeatzCyclingViewTest, TheSentenceStaysInTheColor) {
    enter("200");
    ride(150);
    for (const int target : {0, 3}) {
        live.cycling()->choose(target);
        for (const QSize &size : {landscape, portrait, QSize(788, 427), QSize(640, 480), QSize(640, 360), QSize(476, 360), QSize(360, 616)}) {
            Page page("LiveFrame.qml", properties(), size);
            QTest::qWait(50);
            const std::string where = QStringLiteral("%1 x %2, %3").arg(size.width()).arg(size.height()).arg(page.text("targetText")).toStdString();
            QQuickItem *text = page["targetText"];
            ASSERT_TRUE(text->isVisible());
            EXPECT_LE(text->property("contentWidth").toDouble(), text->width()) << where;
            EXPECT_LE(text->property("contentHeight").toDouble(), text->height()) << where;
            EXPECT_FALSE(text->property("truncated").toBool()) << where;
            EXPECT_TRUE(boxOf(page["block"]).contains(boxOf(text))) << where;
            EXPECT_FALSE(boxOf(text).intersects(boxOf(page["field0"]))) << where;
            if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
                page.window.grabWindow().save(QStringLiteral("%1/cycling-satz-%2-%3x%4.png").arg(qEnvironmentVariable("MOBEATZ_SHOTS")).arg(target).arg(size.width()).arg(size.height()));
        }
    }
}

TEST_F(MobeatzCyclingViewTest, TheGlowBelongsToTheZoneOfThePulse) {
    enter("200");
    ride(300, 120); // red with a calm pulse
    {
        Page page("LiveFrame.qml", properties(), landscape);
        EXPECT_EQ("Rot", page.text("zoneName"));
        EXPECT_EQ("Pulszone 1", page.text("heartZone"));
        EXPECT_FALSE(shown(page, "pulseGlow"));
    }
    ride(80, 178); // white with a high one
    Page page("LiveFrame.qml", properties(), landscape);
    EXPECT_EQ("Weiß", page.text("zoneName"));
    EXPECT_EQ("Pulszone 5", page.text("heartZone"));
    EXPECT_TRUE(shown(page, "pulseGlow"));
}

TEST_F(MobeatzCyclingViewTest, ComesOnceByItselfWithABike) {
    showView("orbit");
    enter("200");
    MobeatzApp app(&manager);
    app.functions()->skip();
    Shell shell(app, landscape);
    app.startSimulation(false);
    ASSERT_TRUE(shows(shell, "orbitView"));
    QTest::qWait(500);
    EXPECT_FALSE(shell["cyclingView"]);

    app.startSimulation(true);
    ASSERT_TRUE(shows(shell, "cyclingView"));
    manager.device()->setPaused(false);
    QTest::qWait(1500);
    // The page that sorts the views unloads this one. It comes back
    QMetaObject::invokeMethod(shell.item.data(), "openPage", Q_ARG(QVariant, QStringLiteral("ViewsPage.qml")));
    EXPECT_TRUE(gone(shell, "cyclingView"));
    QMetaObject::invokeMethod(shell.item.data(), "closePage");
    EXPECT_TRUE(shows(shell, "cyclingView"));

    wipe(shell);
    ASSERT_TRUE(shows(shell, "mapView"));
    EXPECT_TRUE(gone(shell, "cyclingView"));
    QTest::qWait(1500);
    EXPECT_FALSE(shell["cyclingView"]) << "only once";

    app.startSimulation(false); // an elliptical begins with the last other view
    QTest::qWait(1000);
    EXPECT_FALSE(shell["cyclingView"]);
    app.startSimulation(true); // the next bike again
    EXPECT_TRUE(shows(shell, "cyclingView"));
    app.startSimulation(false);
    QTest::qWait(1000);
    settings.qsettings.sync();
    EXPECT_EQ("map", settings.qsettings.value(QStringLiteral("mobeatz/last_view")).toString());
    app.stopSimulation();
}

TEST_F(MobeatzCyclingViewTest, TheAppKeepsTheSuggestionUpToDate) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/levelSuggestion"), true);
    settings.qsettings.sync();
    enter("200");
    MobeatzApp app(&manager);
    app.startSimulation(true);
    ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->levelSuggestion()->level() > 0; }, 10000));
    app.live()->cycling()->choose(3);
    EXPECT_TRUE(QTest::qWaitFor([&] { return app.live()->levelSuggestion()->state() == LevelSuggestion::Learning; }, 10000));
    app.stopSimulation();
}

TEST_F(MobeatzCyclingViewTest, StaysAwayWhenItIsHidden) {
    showView("orbit");
    settings.qsettings.setValue(QStringLiteral("mobeatz/hidden_views"), QStringLiteral("cycling"));
    settings.qsettings.sync();
    MobeatzApp app(&manager);
    app.functions()->skip();
    Shell shell(app, landscape);
    app.startSimulation(true);
    EXPECT_TRUE(shows(shell, "orbitView"));
    QTest::qWait(500);
    EXPECT_FALSE(shell["cyclingView"]);
    app.stopSimulation();
}

// It is not on the list any more, but the first bike without it would be a riddle. It stands behind the others for this ride
TEST_F(MobeatzCyclingViewTest, ComesOnceAlsoWhenItWasRemoved) {
    showView("orbit");
    setViews("landscape,orbit,map,-poster,-core,-mountains,-ladder,-cycling,-comic,-horizont");
    enter("200");
    MobeatzApp app(&manager);
    app.functions()->skip();
    Shell shell(app, landscape);
    app.startSimulation(false);
    ASSERT_TRUE(shows(shell, "orbitView"));
    EXPECT_EQ(3, count(shell));

    app.startSimulation(true);
    ASSERT_TRUE(shows(shell, "cyclingView"));
    EXPECT_EQ(4, count(shell));
    QTest::qWait(500); // it has slid in
    wipe(shell);
    EXPECT_EQ("map", current(shell));
    openViews(shell);
    EXPECT_FALSE(shell["row_cycling"]) << "it stays removed";
    shell.click("doneButton");
    ASSERT_TRUE(shows(shell, "mapView")) << "only once";

    app.startSimulation(false);
    ASSERT_TRUE(QTest::qWaitFor([&] { return count(shell) == 3; }, 3000));
    EXPECT_EQ("map", current(shell));
    app.startSimulation(true); // the next bike again
    EXPECT_TRUE(shows(shell, "cyclingView"));
    app.startSimulation(false); // and from there back to the last other view
    ASSERT_TRUE(QTest::qWaitFor([&] { return count(shell) == 3; }, 3000));
    EXPECT_EQ("map", current(shell));
    app.stopSimulation();
    settings.qsettings.sync();
    EXPECT_EQ("map", settings.qsettings.value(QStringLiteral("mobeatz/last_view")).toString());
}

TEST_F(MobeatzCyclingViewTest, TheFirstShownOneComesWhenThereAreSeveral) {
    showView("orbit");
    setViews("cycling-2,orbit,cycling,map,cycling-3", "cycling-2");
    enter("200");
    MobeatzApp app(&manager);
    app.functions()->skip();
    Shell shell(app, landscape);
    app.startSimulation(true);
    ASSERT_TRUE(shows(shell, "cyclingView"));
    EXPECT_EQ("cycling", current(shell));
    shell["pages"]->setProperty("currentIndex", 3); // Cycling 3 by hand: the page of the views leads back to it
    QTest::qWait(500);
    ASSERT_EQ("cycling-3", current(shell));
    openViews(shell);
    shell.click("doneButton");
    ASSERT_TRUE(shows(shell, "cyclingView"));
    EXPECT_EQ("cycling-3", current(shell));
    app.startSimulation(false);
    QTest::qWait(1000);
    settings.qsettings.sync();
    EXPECT_EQ("orbit", settings.qsettings.value(QStringLiteral("mobeatz/last_view")).toString()); // none of the three
    app.stopSimulation();
}

TEST_F(MobeatzCyclingViewTest, GoesWhenItIsRemovedDuringTheRide) {
    showView("map");
    setViews("cycling,landscape,map,-orbit,-poster,-core,-mountains,-ladder,-comic,-horizont");
    enter("200");
    MobeatzApp app(&manager);
    app.functions()->skip();
    Shell shell(app, landscape);
    app.startSimulation(true);
    ASSERT_TRUE(shows(shell, "cyclingView"));
    openViews(shell);
    shell.click("remove_cycling");
    EXPECT_EQ("Cycling entfernt. Am Rad erscheint sie trotzdem einmal.", shell.text("undoText"));
    shell.click("doneButton");
    ASSERT_TRUE(shows(shell, "mapView"));
    EXPECT_EQ(2, count(shell));
    app.stopSimulation();
}

TEST_F(MobeatzCyclingViewTest, AsksForTheFtpWithoutOne) {
    for (const QSize &size : {landscape, portrait}) {
        BodyData().saveFtp("");
        MobeatzApp app(&manager);
        app.functions()->skip();
        Shell shell(app, size);
        app.startSimulation(true);
        ASSERT_TRUE(shows(shell, "ftpMissing"));
        EXPECT_TRUE(gone(shell, "color1"));
        EXPECT_FALSE(shell["zoneName"]->isVisible());
        manager.device()->setPaused(false);
        ASSERT_TRUE(QTest::qWaitFor([&] { return app.live()->running(); }, 3000));
        shell.click("ftpButton");
        ASSERT_TRUE(shows(shell, "ftpCard"));
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            shell.window.grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS"))
                .filePath(QStringLiteral("cycling-ftp-karte-%1.png").arg(size.width())));
        for (const char *wrong : {"", "20"}) {
            shell.type("ftpCardField", QLatin1String(wrong));
            shell.click("ftpCardAccept");
            EXPECT_EQ("Bitte gib deinen FTP zwischen 50 und 600 Watt ein.", shell.text("ftpCardError")) << wrong;
        }
        QVariant handled;
        QMetaObject::invokeMethod(shell.item.data(), "goBack", Q_RETURN_ARG(QVariant, handled));
        EXPECT_TRUE(handled.toBool());
        EXPECT_TRUE(gone(shell, "ftpCard"));
        shell.click("ftpButton");
        ASSERT_TRUE(shows(shell, "ftpCard"));
        shell.type("ftpCardField", "215");
        shell.click("ftpCardAccept");
        EXPECT_TRUE(gone(shell, "ftpCard"));
        EXPECT_TRUE(shows(shell, "color1"));
        EXPECT_TRUE(gone(shell, "ftpMissing"));
        EXPECT_EQ("215", app.body()->ftp());
        app.stopSimulation();
    }
}

TEST_F(MobeatzCyclingViewTest, Screenshots) {
    ride(150);
    EXPECT_TRUE(shoot(live, "cycling-ohne-ftp"));
    enter("200");
    ride(150);
    int tap = 0;
    for (const auto &[name, power, heart] : QVector<std::tuple<const char *, double, double>>{
             {"weiss", 85, 112}, {"blau", 131, 125}, {"gruen", 170, 148}, {"gelb", 196, 163}, {"rot", 262, 179}}) {
        ride(power, heart);
        live.cycling()->trainingFinished();
        for (int i = 0; i <= tap % 4 && tap > 0; i++) // no target, middle, upper part and so on
            live.cycling()->choose(tap + 1 > 5 ? 5 : tap + 1);
        tap++;
        EXPECT_TRUE(shoot(live, qPrintable(QStringLiteral("cycling-") + QLatin1String(name))));
        EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")),
                                      QStringLiteral("cycling-%1-ruhig").arg(QLatin1String(name)), properties()));
    }
    switchExtraFields(settings.qsettings, true);
    ride(170, 148);
    EXPECT_TRUE(shoot(live, "cycling-zusatzfelder"));
}

} // namespace
