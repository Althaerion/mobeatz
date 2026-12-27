#include "Tools/testsettings.h"
#include "viewchecks.h"

#include <QColor>
#include <QJSValue>
#include <iostream>

namespace {

/** The view Comic: the pulse in a jagged star, the values in boxes. */
class MobeatzComicViewTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzComicView")};
    LiveState live;
    MobeatzComicViewTest() {
        settings.qsettings.clear();
        settings.qsettings.setValue(HeartZones::restingKey, 58);
        settings.qsettings.setValue(HeartZones::maximumKey, 182); // limits 120, 132, 145, 157, 170
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("comic"));
        settings.qsettings.sync();
        settings.activate();
    }
    void ride(double heart, double power = 223) {
        StaticTrainer trainer(power, heart, 78, 12);
        trainer.setSeconds(2055);
        live.update(&trainer);
    }
    QVariantMap properties(bool reducedMotion = false) {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)}, {QStringLiteral("reducedMotion"), reducedMotion}};
    }
    static bool shown(const Page &page, const char *name) { return page[name] && page[name]->isVisible(); }
    static double number(const Page &page, const char *name, const char *property) {
        return page[name]->property(property).toDouble();
    }
    static double brightness(const QImage &image) {
        double sum = 0;
        for (int y = 0; y < image.height(); y++)
            for (int x = 0; x < image.width(); x++)
                sum += qGray(image.pixel(x, y));
        return sum / image.height() / image.width() / 255;
    }
};

TEST_F(MobeatzComicViewTest, ShowsThePulseTheZoneNameOfTheAppAndTheValues) {
    ride(150);
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", properties(), size);
        ASSERT_TRUE(page["comicView"]);
        EXPECT_EQ(QStringLiteral("150"), page.text("pulse"));
        EXPECT_EQ(live.zoneName().toUpper() + '!', page.text("zoneName"));
        EXPECT_EQ(QStringLiteral("34:15"), page.text("fieldTime"));
        EXPECT_EQ(QStringLiteral("223"), page.text("field0"));
        EXPECT_EQ(QStringLiteral("78"), page.text("field1"));
        EXPECT_EQ(QStringLiteral("12"), page.text("field2"));
        EXPECT_EQ(QStringLiteral("efficiency"), page["field3"]->property("metricId").toString());
    }
}

TEST_F(MobeatzComicViewTest, EveryZoneHasItsColorsAndNoPulseIsGray) {
    QStringList colors;
    for (const double heart : {qQNaN(), 125.0, 138.0, 150.0, 163.0, 175.0}) {
        ride(heart);
        Page page("LiveFrame.qml", properties(true), landscape);
        colors << page["comicView"]->property("topColor").value<QColor>().name();
        if (qIsNaN(heart)) {
            EXPECT_EQ(QStringLiteral("KEIN PULS"), page.text("zoneName"));
            EXPECT_EQ(QStringLiteral("–"), page.text("pulse"));
        }
    }
    EXPECT_EQ((QStringList{"#d3d3cd", "#5ec8f2", "#7be07b", "#ffe11a", "#ff8a1f", "#ff4257"}), colors);
}

TEST_F(MobeatzComicViewTest, ShoutsOnAChangeOfTheZoneButNotMoreThanEveryTenSeconds) {
    ride(138);
    Page page("LiveFrame.qml", properties(), landscape);
    QTest::qWait(200);
    EXPECT_FALSE(shown(page, "shout")) << "not for the zone the view begins with";
    ride(150);
    QTest::qWait(100);
    ASSERT_TRUE(shown(page, "shout"));
    EXPECT_EQ(QStringLiteral("WUMM!"), page.text("shout"));
    EXPECT_TRUE(QTest::qWaitFor([&] { return !shown(page, "shout"); }, 2000)) << "only for a moment";
    ride(138);
    QTest::qWait(100);
    EXPECT_FALSE(shown(page, "shout")) << "not again so soon";
    QTest::qWait(9000);
    ride(qQNaN()); // a lost pulse is no change of the zone
    ride(138);
    QTest::qWait(100);
    EXPECT_FALSE(shown(page, "shout"));
    ride(125);
    QTest::qWait(100);
    ASSERT_TRUE(shown(page, "shout"));
    EXPECT_EQ(QStringLiteral("PUH!"), page.text("shout"));
}

TEST_F(MobeatzComicViewTest, StandsStillWithReducedMotion) {
    ride(150);
    Page page("LiveFrame.qml", properties(true), landscape);
    ride(178);
    QTest::qWait(300);
    EXPECT_FALSE(shown(page, "shout"));
    const QImage first = page.window.grabWindow();
    for (int i = 0; i < 6; i++) {
        QTest::qWait(120);
        EXPECT_TRUE(first == page.window.grabWindow()) << i;
    }
}

TEST_F(MobeatzComicViewTest, BeatsWithTheHeartWithoutFlashing) {
    for (const double heart : {138.0, 180.0}) {
        ride(heart);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(), size);
            QTest::qWait(1000); // colors have arrived
            EXPECT_TRUE(beats(page)) << heart;
            page["heartBeat"]->setProperty("active", false);
            const auto corners = [&] { return page["star"]->property("corners").value<QJSValue>().toVariant().toList(); };
            const auto lit = [&](double phase) {
                page["heartBeat"]->setProperty("phase", phase);
                QTest::qWait(60);
                return page.window.grabWindow();
            };
            const QImage rest = lit(1);
            const QVariantList calm = corners();
            const QImage beat = lit(0);
            EXPECT_NE(calm, corners()) << "the star " << heart;
            EXPECT_GT(number(page, "pulse", "scale"), 1) << heart;
            EXPECT_LT(qAbs(brightness(beat) - brightness(rest)), 0.02) << heart << " " << size.width();
        }
    }
}

// The effect of the zones 4 and 5: longer spikes. The switch of the FieldEditor takes it away, the heart still beats
TEST_F(MobeatzComicViewTest, TheStarGrowsFromZone4AndTheSwitchTakesThatAway) {
    double before = 0;
    for (const double heart : {150.0, 163.0, 171.0, 182.0}) {
        ride(heart);
        Page page("LiveFrame.qml", properties(true), landscape);
        const double flare = number(page, "comicView", "flare");
        EXPECT_EQ(heart < 157, flare == 0) << heart;
        if (heart >= 157) {
            EXPECT_GT(flare, before) << heart;
        }
        before = flare;
    }
    for (const QSize &size : {landscape, portrait}) {
        settings.qsettings.remove(QStringLiteral("mobeatz/fields"));
        settings.qsettings.sync();
        Page page("LiveFrame.qml", properties(), size);
        page.clickMore("fieldsButton");
        QTest::qWait(300);
        page.click("effectButton");
        EXPECT_TRUE(QTest::qWaitFor([&] { return number(page, "comicView", "flare") == 0; }, 2000)) << size.width();
        EXPECT_TRUE(beats(page));
    }
}

TEST_F(MobeatzComicViewTest, KeepsItsPartsApart) {
    expectPartsApart({"badge", "pauseButton", "moreButton", "fieldTime", "field0", "field1", "field2", "field3", "pulse",
                      "zoneName"});
    expectTheBadgeMovesNothing({"fieldTime", "field0", "field1", "field2", "field3", "pulse", "zoneName"});
    expectEveryMetricFits({"fieldTime", "field0", "field1", "field2", "field3"});
}

TEST_F(MobeatzComicViewTest, NothingReachesIntoTheFieldsBelow) {
    ride(181);
    switchExtraFields(settings.qsettings, true);
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", properties(true), size);
        QTest::qWait(100);
        const QImage image = page.window.grabWindow();
        const double ratio = double(image.width()) / size.width();
        const int row = qRound((boxOf(page["extraGround"]).top() + 1) * ratio);
        for (int x = 0; x < image.width(); x++)
            ASSERT_EQ(QColor("#ff4257"), image.pixelColor(x, row)) << x << " of " << size.width();
    }
}

// Boxes like those above them, every one in a color of its own, on the paper of the zone
TEST_F(MobeatzComicViewTest, TheTwoMoreFieldsStandInColoredBoxes) {
    switchExtraFields(settings.qsettings, true);
    for (const double heart : {125.0, 150.0}) {
        ride(heart);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(true), size);
            QTest::qWait(100);
            const QImage image = page.window.grabWindow();
            const double ratio = double(image.width()) / size.width();
            const auto color = [&](const QPointF &at) { return image.pixelColor((at * ratio).toPoint()).name(); };
            const QRectF ground = boxOf(page["extraGround"]);
            EXPECT_EQ(page["comicView"]->property("topColor").value<QColor>().name(), color(ground.bottomLeft() + QPointF(3, -3))) << size.width();
            QStringList boxes;
            for (const char *name : {"extraBox1", "extraBox2"}) {
                ASSERT_TRUE(shown(page, name));
                const QRectF box = boxOf(page[name]);
                EXPECT_TRUE(ground.contains(box)) << name;
                boxes << color(box.topRight() + QPointF(-10, 10));
                EXPECT_GT(QColor(boxes.last()).hsvSaturation(), 80) << name << " is colored, not " << qPrintable(boxes.last());
                EXPECT_EQ("#111111", color(QPointF(box.left() + 1, box.center().y())).toStdString()) << "its line";
            }
            EXPECT_NE(boxes.at(0), boxes.at(1));
            EXPECT_TRUE(boxOf(page["extraBox1"]).contains(boxOf(page["extraField1"]))) << size.width();
            EXPECT_TRUE(boxOf(page["extraBox2"]).contains(boxOf(page["extraField2"]))) << size.width();
        }
    }
}

// Printed for the ticket. Without a GPU, so compare with the other views and not with the phone
TEST_F(MobeatzComicViewTest, TakesItsTimeForAPicture) {
    ride(178);
    for (const char *view : {"comic", "poster", "core", "horizont"}) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
        settings.qsettings.sync();
        Page page("LiveFrame.qml", properties(), portrait);
        QTest::qWait(1000);
        page["heartBeat"]->setProperty("active", false);
        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < 30; i++) {
            page["heartBeat"]->setProperty("phase", i % 2 ? 0.1 : 0.2);
            page.window.grabWindow();
        }
        std::cout << view << ": " << clock.nsecsElapsed() / 30 / 1e6 << " ms per picture" << std::endl;
    }
}

TEST_F(MobeatzComicViewTest, Screenshots) {
    for (const auto &[name, heart] : QVector<std::pair<const char *, double>>{
             {"ohne-puls", qQNaN()}, {"zone1", 125}, {"zone2", 138}, {"zone3", 151}, {"zone4", 163}, {"zone5", 181}}) {
        ride(heart);
        EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")),
                                      QStringLiteral("comic-") + QLatin1String(name), properties(true)));
    }
    ride(150);
    switchExtraFields(settings.qsettings, true);
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")), QStringLiteral("comic-zusatzfelder"),
                                  properties(true)));
    switchExtraFields(settings.qsettings, false);
    const char *folder = std::getenv("MOBEATZ_SHOTS");
    for (const QSize &size : {landscape, portrait, QSize(788, 353), QSize(427, 680)}) { // beside and above the bar of the control
        ride(138);
        Page page("LiveFrame.qml", properties(), size);
        QTest::qWait(1200);
        ride(150);
        QTest::qWait(600);
        if (folder)
            EXPECT_TRUE(page.window.grabWindow().save(QDir(folder).filePath(
                QStringLiteral("comic-wumm-%1x%2.png").arg(size.width()).arg(size.height()))));
    }
}

} // namespace
