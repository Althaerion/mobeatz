#include "Tools/testsettings.h"
#include "viewchecks.h"

#include <QColor>

namespace {

/** The view Horizont: the pulse in a sun above a floor that runs towards the viewer. Calm, nothing flashes. */
class MobeatzHorizonViewTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzHorizonView")};
    LiveState live;
    MobeatzHorizonViewTest() {
        settings.qsettings.clear();
        settings.qsettings.setValue(HeartZones::restingKey, 58);
        settings.qsettings.setValue(HeartZones::maximumKey, 182); // limits 120, 132, 145, 157, 170
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("horizont"));
        settings.qsettings.sync();
        settings.activate();
    }
    void ride(double heart) {
        StaticTrainer trainer(223, heart, 78, 12);
        trainer.setSeconds(2055);
        live.update(&trainer);
    }
    QVariantMap properties(bool reducedMotion = false) {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)}, {QStringLiteral("reducedMotion"), reducedMotion}};
    }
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

TEST_F(MobeatzHorizonViewTest, ShowsThePulseInTheSunTheZoneNameAndTheValues) {
    ride(150);
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", properties(), size);
        ASSERT_TRUE(page["horizonView"]);
        EXPECT_EQ(QStringLiteral("150"), page.text("pulse"));
        EXPECT_EQ(live.zoneName(), page.text("zoneName"));
        EXPECT_EQ(QStringLiteral("34:15"), page.text("fieldTime"));
        EXPECT_EQ(QStringLiteral("223"), page.text("field0"));
        EXPECT_EQ(QStringLiteral("78"), page.text("field1"));
        EXPECT_EQ(QStringLiteral("12"), page.text("field2"));
        EXPECT_EQ(QStringLiteral("efficiency"), page["field3"]->property("metricId").toString());
        EXPECT_TRUE(boxOf(page["sunGlow"]).contains(boxOf(page["pulse"]).center())) << size.width();
        // The disc itself stays clear of the buttons, only its glow goes behind them
        const QPointF middle = boxOf(page["pulse"]).center();
        const double radius = number(page, "sunGlow", "radius") * 1.035;
        for (const char *button : {"pauseButton", "moreButton", "fieldTime"})
            EXPECT_FALSE(QRectF(boxOf(page["sunGlow"]).center().x() - radius, middle.y() - radius * 0.87, 2 * radius,
                                2 * radius).intersects(boxOf(page[button]))) << button << " " << size.width();
    }
}

TEST_F(MobeatzHorizonViewTest, HasNoPureWhiteAndSaysThatThereIsNoPulse) {
    for (const double heart : {qQNaN(), 125.0, 181.0}) {
        ride(heart);
        Page page("LiveFrame.qml", properties(true), portrait);
        QTest::qWait(100);
        if (qIsNaN(heart)) {
            EXPECT_EQ(QStringLiteral("kein Puls"), page.text("zoneName"));
            EXPECT_EQ(QStringLiteral("–"), page.text("pulse"));
        }
        const QImage image = page.window.grabWindow();
        const double ratio = double(image.width()) / portrait.width();
        int white = 0;
        for (int y = qRound((boxOf(page["controls"]).bottom() + 4) * ratio); y < image.height(); y++) // below the buttons of the frame
            for (int x = 0; x < image.width(); x++)
                white += qGray(image.pixel(x, y)) > 245;
        EXPECT_EQ(0, white) << heart;
    }
}

// The sun beats gently with the pulse and the floor runs slowly. Nothing flashes
TEST_F(MobeatzHorizonViewTest, MovesCalmlyWithoutFlashing) {
    for (const double heart : {138.0, 181.0}) {
        ride(heart);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(), size);
            QTest::qWait(1000); // colors have arrived
            const QImage first = page.window.grabWindow();
            double darkest = 1, brightest = 0;
            bool moved = false;
            for (int i = 0; i < 25; i++) {
                QTest::qWait(20);
                const QImage image = page.window.grabWindow();
                moved = moved || image != first;
                darkest = qMin(darkest, brightness(image));
                brightest = qMax(brightest, brightness(image));
            }
            EXPECT_TRUE(moved) << heart;
            EXPECT_LT(brightest - darkest, 0.02) << heart << " " << size.width();
            EXPECT_TRUE(beats(page));
            page["heartBeat"]->setProperty("active", false);
            page["heartBeat"]->setProperty("phase", 1);
            const double rest = number(page, "pulse", "scale");
            page["heartBeat"]->setProperty("phase", 0.225);
            EXPECT_GT(number(page, "pulse", "scale"), rest) << heart;
            EXPECT_LT(number(page, "pulse", "scale"), 1.05) << heart;
        }
    }
}

TEST_F(MobeatzHorizonViewTest, StandsStillWithReducedMotion) {
    ride(181);
    Page page("LiveFrame.qml", properties(true), landscape);
    QTest::qWait(300);
    const QImage first = page.window.grabWindow();
    for (int i = 0; i < 6; i++) {
        QTest::qWait(120);
        EXPECT_TRUE(first == page.window.grabWindow()) << i;
    }
}

TEST_F(MobeatzHorizonViewTest, TheSunGlowsStrongerFromZone4AndTheSwitchTakesThatAway) {
    double before = 0;
    for (const double heart : {150.0, 163.0, 171.0, 182.0}) {
        ride(heart);
        Page page("LiveFrame.qml", properties(true), landscape);
        const double heat = number(page, "sunGlow", "heat");
        EXPECT_EQ(heart < 157, heat == 0) << heart;
        if (heart >= 157) {
            EXPECT_GT(heat, before) << heart;
        }
        before = heat;
    }
    for (const QSize &size : {landscape, portrait}) {
        settings.qsettings.remove(QStringLiteral("mobeatz/fields"));
        settings.qsettings.sync();
        Page page("LiveFrame.qml", properties(), size);
        page["heartBeat"]->setProperty("active", false);
        QTest::qWait(300);
        const QImage glowing = page.window.grabWindow();
        page.clickMore("fieldsButton");
        QTest::qWait(300);
        page.click("effectButton");
        EXPECT_TRUE(QTest::qWaitFor([&] { return number(page, "sunGlow", "heat") == 0; }, 2000)) << size.width();
        page["heartBeat"]->setProperty("active", true);
        EXPECT_TRUE(beats(page));

        Page without("LiveFrame.qml", properties(true), size);
        QTest::qWait(300);
        const QRectF box = boxOf(without["sunGlow"]);
        const double ratio = double(glowing.width()) / size.width();
        // Beside the sun, where only the glow is
        const QPoint beside = (QPointF(box.center().x() - number(without, "sunGlow", "radius") * 1.15, box.center().y()) * ratio).toPoint();
        settings.qsettings.remove(QStringLiteral("mobeatz/fields"));
        settings.qsettings.sync();
        Page with("LiveFrame.qml", properties(true), size);
        QTest::qWait(300);
        EXPECT_NE(with.window.grabWindow().pixel(beside), without.window.grabWindow().pixel(beside)) << size.width();
    }
}

TEST_F(MobeatzHorizonViewTest, KeepsItsPartsApart) {
    expectPartsApart({"badge", "pauseButton", "moreButton", "fieldTime", "field0", "field1", "field2", "field3", "pulse",
                      "zoneName"});
    expectTheBadgeMovesNothing({"fieldTime", "field0", "field1", "field2", "field3", "pulse", "zoneName"});
    expectEveryMetricFits({"fieldTime", "field0", "field1", "field2", "field3"});
}

TEST_F(MobeatzHorizonViewTest, Screenshots) {
    for (const auto &[name, heart] : QVector<std::pair<const char *, double>>{
             {"ohne-puls", qQNaN()}, {"zone1", 125}, {"zone2", 138}, {"zone3", 151}, {"zone4", 163}, {"zone5", 181}}) {
        ride(heart);
        EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")),
                                      QStringLiteral("horizont-") + QLatin1String(name), properties(true)));
    }
    ride(163);
    switchExtraFields(settings.qsettings, true);
    EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")),
                                  QStringLiteral("horizont-zusatzfelder"), properties(true)));
}

} // namespace
