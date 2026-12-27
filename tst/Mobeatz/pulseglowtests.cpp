#include "Tools/testsettings.h"
#include "viewchecks.h"

#include <iostream>

/** The glow around the pulse, the same element in every view. */
class MobeatzPulseGlowTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPulseGlow")};
    // Without Comic: its effect in the zones 4 and 5 is the star itself, see comicviewtests
    const QStringList views{"landscape", "orbit", "poster", "core", "mountains", "ladder", "map", "cycling"};
    MobeatzPulseGlowTest() {
        settings.qsettings.clear();
        // Limits 120, 132, 145, 157, 170
        settings.qsettings.setValue(HeartZones::restingKey, 58);
        settings.qsettings.setValue(HeartZones::maximumKey, 182);
        settings.qsettings.sync();
        settings.activate();
    }
    void open(const QString &view) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), view);
        settings.qsettings.sync();
    }
    static QVariantMap properties(LiveState &live, bool reduced = false) {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)}, {QStringLiteral("reducedMotion"), reduced}};
    }
    static double number(QQuickItem *item, const char *name) { return item->property(name).toDouble(); }
    /** Average of the whole picture, 0 to 1. */
    static double brightness(const QImage &image) {
        double sum = 0;
        for (int y = 0; y < image.height(); y++)
            for (int x = 0; x < image.width(); x++)
                sum += qGray(image.pixel(x, y));
        return sum / image.height() / image.width() / 255;
    }
};

TEST_F(MobeatzPulseGlowTest, BeginsInZone4InEveryView) {
    for (const QString &view : views) {
        open(view);
        for (const auto &[heart, glows] : QVector<std::pair<double, bool>>{
                 {qQNaN(), false}, {125, false}, {156, false}, {157, true}, {169, true}, {170, true}, {200, true}}) {
            LiveState live;
            StaticTrainer trainer(150, heart, 60, 7);
            live.update(&trainer);
            Page page("LiveFrame.qml", properties(live), landscape);
            ASSERT_TRUE(page["pulseGlow"]) << qPrintable(view);
            EXPECT_EQ(glows, page["pulseGlow"]->isVisible()) << qPrintable(view) << " " << heart;
        }
    }
}

TEST_F(MobeatzPulseGlowTest, EndsWithThePulse) {
    open(QStringLiteral("orbit"));
    LiveState live;
    StaticTrainer trainer(150, 175, 60, 7);
    live.update(&trainer);
    Page page("LiveFrame.qml", properties(live), landscape);
    ASSERT_TRUE(page["pulseGlow"] && page["pulseGlow"]->isVisible());
    trainer.setHeart(0);
    live.update(&trainer);
    EXPECT_TRUE(QTest::qWaitFor([&] { return !page["pulseGlow"]->isVisible(); }, 2000));
}

TEST_F(MobeatzPulseGlowTest, FlamesGrowWithTheDistanceToTheLimitOfZone5) {
    open(QStringLiteral("ladder"));
    double before = -1;
    for (const double heart : {165, 170, 174, 178, 182}) {
        LiveState live;
        StaticTrainer trainer(150, heart, 60, 7);
        live.update(&trainer);
        Page page("LiveFrame.qml", properties(live), landscape);
        ASSERT_TRUE(page["pulseGlow"]);
        const double heat = number(page["pulseGlow"], "heat");
        EXPECT_EQ(heart < 170, heat == 0) << heart;
        EXPECT_GT(heat, before) << heart;
        EXPECT_LE(heat, 1) << heart;
        before = heat;
    }
    LiveState live;
    StaticTrainer trainer(150, 215, 60, 7); // above the maximum
    live.update(&trainer);
    Page page("LiveFrame.qml", properties(live), landscape);
    EXPECT_EQ(1, number(page["pulseGlow"], "heat"));
}

TEST_F(MobeatzPulseGlowTest, TheEdgeWidensWithTheBeatAndMoreInZone5) {
    open(QStringLiteral("orbit"));
    double restBefore = 0, beatBefore = 0;
    for (const double heart : {163, 171, 181}) {
        LiveState live;
        StaticTrainer trainer(150, heart, 60, 7);
        live.update(&trainer);
        Page page("LiveFrame.qml", properties(live), landscape);
        QQuickItem *glow = page["pulseGlow"];
        ASSERT_TRUE(glow);
        EXPECT_TRUE(QTest::qWaitFor([&] { return number(glow, "beat") > 0.5; }, 3000)) << heart; // follows the heart
        // From here the beat is held, so that the result does not depend on when a picture is taken
        page["heartBeat"]->setProperty("active", false);
        const auto lit = [&](double phase) {
            page["heartBeat"]->setProperty("phase", phase);
            QVector<QImage> images;
            for (int i = 0; i < 8; i++) { // the flames move
                QTest::qWait(60);
                images.append(page.window.grabWindow());
            }
            glow->setProperty("visible", false);
            const QImage without = page.window.grabWindow();
            glow->setProperty("visible", true);
            double sum = 0;
            for (const QImage &image : images)
                for (int y = 0; y < image.height(); y++)
                    for (int x = 0; x < image.width(); x++)
                        sum += image.pixel(x, y) != without.pixel(x, y);
            return sum / images.size();
        };
        const double rest = lit(1), beat = lit(0);
        std::cout << heart << " bpm, lit pixels at rest " << rest << ", in the beat " << beat << std::endl;
        EXPECT_GT(rest, 1.1 * restBefore) << heart;
        EXPECT_GT(beat, 1.1 * rest) << heart;
        EXPECT_GT(beat, beatBefore) << heart;
        restBefore = rest;
        beatBefore = beat;
    }
}

TEST_F(MobeatzPulseGlowTest, BeatsAtTheEdgeAndThePictureStaysAsBright) {
    for (const QString &view : views) {
        open(view);
        for (const double heart : {163, 180}) {
            LiveState live;
            StaticTrainer trainer(150, heart, 0, 7); // nothing turns
            for (int second = 0; second < 20; second++) {
                trainer.setSeconds(second);
                live.update(&trainer);
            }
            Page page("LiveFrame.qml", properties(live), landscape);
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
            EXPECT_TRUE(moved) << qPrintable(view) << " " << heart;
            EXPECT_LT(brightest - darkest, 0.02) << qPrintable(view) << " " << heart;
        }
    }
}

TEST_F(MobeatzPulseGlowTest, IsACalmColorWithReducedMotion) {
    for (const QString &view : views) {
        open(view);
        for (const double heart : {163, 180}) {
            LiveState live;
            StaticTrainer trainer(150, heart, 60, 7);
            live.update(&trainer);
            Page page("LiveFrame.qml", properties(live, true), landscape);
            ASSERT_TRUE(page["pulseGlow"] && page["pulseGlow"]->isVisible());
            QTest::qWait(100);
            const QImage first = page.window.grabWindow();
            for (int i = 0; i < 6; i++) {
                QTest::qWait(90);
                EXPECT_TRUE(first == page.window.grabWindow()) << qPrintable(view) << " " << heart;
            }
        }
    }
}

// The switch of the FieldEditor. A new view belongs into the list above, then it is checked here too
TEST_F(MobeatzPulseGlowTest, CanBeSwitchedOffForEachViewWithTheHeartStillBeating) {
    for (const QString &view : views) {
        for (const double heart : {163, 180}) {
            settings.qsettings.remove(QStringLiteral("mobeatz/fields"));
            open(view);
            LiveState live;
            StaticTrainer trainer(150, heart, 60, 7);
            live.update(&trainer);
            {
                Page page("LiveFrame.qml", properties(live), landscape);
                page.clickMore("fieldsButton");
                ASSERT_TRUE(page["effectButton"] && page["effectButton"]->isVisible()) << qPrintable(view);
                EXPECT_EQ(QStringLiteral("Puls-Effekt: an"), page.text("effectButton"));
                page.click("effectButton");
                EXPECT_EQ(QStringLiteral("Puls-Effekt: aus"), page.text("effectButton"));
                EXPECT_TRUE(QTest::qWaitFor([&] { return !page["pulseGlow"]->isVisible(); }, 2000)) << qPrintable(view);
                EXPECT_TRUE(beats(page)) << qPrintable(view);
            }
            for (const QSize &size : {landscape, portrait}) { // stored, for both orientations
                Page page("LiveFrame.qml", properties(live), size);
                QTest::qWait(50);
                EXPECT_FALSE(page["pulseGlow"]->isVisible()) << qPrintable(view) << " " << size.width();
                EXPECT_TRUE(beats(page)) << qPrintable(view);
            }
            open(view == views.first() ? views.last() : views.first()); // another view still has it
            {
                Page page("LiveFrame.qml", properties(live), landscape);
                EXPECT_TRUE(page["pulseGlow"]->isVisible()) << qPrintable(view);
            }
            open(view);
            Page page("LiveFrame.qml", properties(live), portrait);
            page.clickMore("fieldsButton");
            QTest::qWait(300);
            page.click("effectButton");
            EXPECT_TRUE(QTest::qWaitFor([&] { return page["pulseGlow"]->isVisible(); }, 2000)) << qPrintable(view);
        }
    }
}

TEST_F(MobeatzPulseGlowTest, Screenshots) {
    for (const QString &view : views) {
        open(view);
        for (const auto &[name, heart] : QVector<std::pair<const char *, double>>{
                 {"zone3", 151}, {"zone4", 163}, {"zone5-anfang", 171}, {"zone5-hoch", 181}}) {
            LiveState live;
            StaticTrainer trainer(185, heart, 62, 12);
            for (int second = 0; second <= 600; second++) {
                trainer.setHeart(qMin(heart, 110 + second * 0.13) + 2 * qSin(second / 17.0) * (second < 580));
                trainer.setSeconds(second);
                live.update(&trainer);
            }
            EXPECT_TRUE(shoot(live, qPrintable(QStringLiteral("glut-") + view + '-' + QLatin1String(name))));
            if (heart == 181)
                EXPECT_TRUE(Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")),
                                              QStringLiteral("glut-") + view + QStringLiteral("-ruhig"), properties(live, true)));
        }
    }
}
