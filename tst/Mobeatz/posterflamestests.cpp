#include "Tools/testsettings.h"
#include "viewchecks.h"

#include <QColor>
#include <QtMath>

namespace {

/** The effect of Plakat in the zones 4 and 5: flames from below, behind the texts. */
class MobeatzPosterFlamesTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPosterFlames")};
    LiveState live;
    MobeatzPosterFlamesTest() {
        settings.qsettings.clear();
        settings.qsettings.setValue(HeartZones::restingKey, 58);
        settings.qsettings.setValue(HeartZones::maximumKey, 182); // limits 120, 132, 145, 157, 170
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("poster"));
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
    static bool burns(const Page &page) { return page["flames"] && page["flames"]->isVisible(); }
    /** How far up the flames reach, in parts of the height, and how many pixels they paint. */
    static std::pair<double, int> painted(Page &page) {
        const QImage with = page.window.grabWindow();
        page["flames"]->setOpacity(0);
        const QImage without = page.window.grabWindow();
        page["flames"]->setOpacity(1);
        int top = with.height(), pixels = 0;
        for (int y = 0; y < with.height(); y++)
            for (int x = 0; x < with.width(); x++)
                if (with.pixel(x, y) != without.pixel(x, y)) {
                    top = qMin(top, y);
                    pixels++;
                }
        return {1 - double(top) / with.height(), pixels};
    }
    static double luminance(const QColor &color) {
        const auto part = [](double v) { return v <= 0.03928 ? v / 12.92 : qPow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * part(color.redF()) + 0.7152 * part(color.greenF()) + 0.0722 * part(color.blueF());
    }
    static QRect pixelsOf(QQuickItem *item, const QImage &image, const QSize &size) {
        const double ratio = double(image.width()) / size.width();
        const QRectF box = boxOf(item);
        return QRectF(box.topLeft() * ratio, box.size() * ratio).toAlignedRect() & image.rect();
    }
};

TEST_F(MobeatzPosterFlamesTest, BurnInTheZones4And5InsteadOfTheYellowFrame) {
    for (const auto &[heart, expected] : QVector<std::pair<double, bool>>{
             {qQNaN(), false}, {125, false}, {156, false}, {157, true}, {169, true}, {181, true}}) {
        ride(heart);
        Page page("LiveFrame.qml", properties(true), landscape);
        EXPECT_EQ(expected, burns(page)) << heart;
        EXPECT_FALSE(page["pulseGlow"]);
    }
}

TEST_F(MobeatzPosterFlamesTest, AreLowInZone4AndRiseInZone5WithTheDistanceToItsLimit) {
    for (const QSize &size : {landscape, portrait}) {
        double before = 0;
        for (const double heart : {163.0, 170.0, 176.0, 182.0}) {
            ride(heart);
            Page page("LiveFrame.qml", properties(true), size);
            QTest::qWait(100);
            ASSERT_TRUE(burns(page)) << heart;
            const double reach = painted(page).first;
            if (heart < 170) {
                EXPECT_GT(reach, 0.08) << size.width();
                EXPECT_LT(reach, 0.3) << size.width();
            }
            EXPECT_GT(reach, before + 0.04) << heart << " " << size.width();
            before = reach;
        }
    }
}

TEST_F(MobeatzPosterFlamesTest, StandBehindAllTexts) {
    ride(181);
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", properties(true), size);
        QTest::qWait(100);
        const QImage with = page.window.grabWindow();
        page["flames"]->setOpacity(0);
        const QImage without = page.window.grabWindow();
        const QColor color = page["pulse"]->property("color").value<QColor>();
        for (const char *name : {"pulse", "zoneName", "fieldTime", "field0", "field1", "field2", "field3"}) {
            const QRect area = pixelsOf(page[name], without, size);
            int ink = 0, lost = 0;
            for (int y = area.top(); y <= area.bottom(); y++)
                for (int x = area.left(); x <= area.right(); x++)
                    if (without.pixelColor(x, y) == color) { // fully covered by a letter, no soft edge
                        ink++;
                        lost += qGray(with.pixel(x, y)) > qGray(color.rgb()) + 4; // rounding
                    }
            EXPECT_GT(ink, 0) << name;
            EXPECT_EQ(0, lost) << name << " " << size.width();
        }
    }
}

// WCAG: 4.5 for texts. Everything behind a text counts, also the shade that shows how much of a section is over
TEST_F(MobeatzPosterFlamesTest, LeaveEnoughContrastForEveryText) {
    for (const double heart : {163.0, 181.0}) {
        ride(heart);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(true), size);
            QQuickItem *shade = page["sectionProgress"];
            shade->setVisible(true);
            shade->setWidth(size.width());
            const QColor ink = page["pulse"]->property("color").value<QColor>();
            const QVector<const char *> names{"pulse", "zoneName", "fieldTime", "field0", "field1", "field2", "field3"};
            for (const char *name : names)
                page[name]->setOpacity(0);
            QTest::qWait(100);
            const QImage image = page.window.grabWindow();
            for (const char *name : names) {
                const QRect area = pixelsOf(page[name], image, size);
                double lowest = 99;
                for (int y = area.top(); y <= area.bottom(); y++)
                    for (int x = area.left(); x <= area.right(); x++)
                        lowest = qMin(lowest, (luminance(image.pixelColor(x, y)) + 0.05) / (luminance(ink) + 0.05));
                EXPECT_GE(lowest, 4.5) << name << " " << heart << " " << size.width();
            }
        }
    }
}

TEST_F(MobeatzPosterFlamesTest, MoveSlowlyAndStandStillWithReducedMotion) {
    ride(181);
    for (const bool reduced : {false, true}) {
        Page page("LiveFrame.qml", properties(reduced), portrait);
        page["heartBeat"]->setProperty("active", false);
        QTest::qWait(1000); // colors have arrived
        const QImage first = page.window.grabWindow();
        QTest::qWait(400);
        EXPECT_EQ(!reduced, first != page.window.grabWindow()) << reduced;
        if (reduced)
            EXPECT_TRUE(burns(page));
    }
}

TEST_F(MobeatzPosterFlamesTest, TheSwitchPutsThemOutWithTheHeartStillBeating) {
    ride(181);
    for (const QSize &size : {landscape, portrait}) {
        settings.qsettings.remove(QStringLiteral("mobeatz/fields"));
        settings.qsettings.sync();
        Page page("LiveFrame.qml", properties(), size);
        ASSERT_TRUE(burns(page));
        page.clickMore("fieldsButton");
        QTest::qWait(300);
        page.click("effectButton");
        EXPECT_TRUE(QTest::qWaitFor([&] { return !burns(page); }, 2000)) << size.width();
        EXPECT_TRUE(beats(page));
    }
}

// The fields below stand on the color of the flames that reach them, without an edge
TEST_F(MobeatzPosterFlamesTest, GoOnBelowTheExtraFields) {
    switchExtraFields(settings.qsettings, true);
    for (const double heart : {163.0, 181.0}) {
        ride(heart);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(true), size);
            QTest::qWait(100);
            const QImage image = page.window.grabWindow();
            const double ratio = double(image.width()) / size.width();
            const int edge = qRound(boxOf(page["extraGround"]).top() * ratio);
            int different = 0;
            for (int x = 0; x < image.width(); x++)
                different += image.pixel(x, edge - 2) != image.pixel(x, edge + 2);
            EXPECT_EQ(0, different) << heart << " " << size.width();
        }
    }
}

TEST_F(MobeatzPosterFlamesTest, Screenshots) {
    for (const auto &[name, heart] : QVector<std::pair<const char *, double>>{
             {"ohne-puls", qQNaN()}, {"zone1", 125}, {"zone2", 138}, {"zone3", 151}, {"zone4", 163},
             {"zone5-anfang", 171}, {"zone5-hoch", 181}}) {
        ride(heart);
        EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")),
                                      QStringLiteral("plakat-") + QLatin1String(name), properties(true)));
    }
    switchExtraFields(settings.qsettings, true);
    for (const auto &[name, heart] : QVector<std::pair<const char *, double>>{{"zone4", 163}, {"zone5", 181}}) {
        ride(heart);
        EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")),
                                      QStringLiteral("plakat-zusatzfelder-") + QLatin1String(name), properties(true)));
    }
}

} // namespace
