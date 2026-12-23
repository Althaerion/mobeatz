#include "Tools/testsettings.h"
#include "heartzones.h"
#include "page.h"
#include "trainingfiles.h"
#include "trainingstore.h"

#include <cmath>
#include <gtest/gtest.h>
#include <memory>

namespace {

class MobeatzPulsePowerPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPulsePowerPage")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    QDateTime now = QDateTime::currentDateTime();

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.setValue(HeartZones::maximumKey, 180);
        settings.qsettings.sync();
        settings.activate();
        store = std::make_unique<TrainingStore>(folder.path());
    }
    /** Blocks of other length and power, the pulse nears its value like a real one and gets tired. */
    QString add(int daysAgo, int seconds, double rest, double swing = 1, double hardest = 1) {
        double pulse = rest;
        const QString id = storeTraining(*store, now.addDays(-daysAgo).addSecs(-7200), seconds, [=](int s) mutable {
            const auto power = [=](int s) {
                const double steps[] = {100, 170, 130, 205, 115, 150, 190, 90, 160};
                return hardest * (150 + swing * (steps[(s / 95 + s / 260) % 9] - 150 + 6 * std::sin(s / 11.0)));
            };
            pulse += (rest + 0.42 * power(qMax(0, s - 12)) + 8.0 * s / 3600 - pulse) / 38;
            return TrainingSecond{power(s), pulse, 62, 6};
        });
        store->edit(id, {{"kind", "grundlage"}});
        return id;
    }
    QVariantMap properties(QVariantMap others) {
        others["trainings"] = QVariant::fromValue(store.get());
        return others;
    }
    static bool shows(Page &page, const char *name) { return page[name] && page[name]->isVisible(); }
    static void picture(Page &page, const char *name) {
        const QString shots = qEnvironmentVariable("MOBEATZ_SHOTS");
        QTest::qWait(400);
        const QImage image = page.window.grabWindow();
        EXPECT_FALSE(image.isNull());
        if (!shots.isEmpty()) {
            EXPECT_TRUE(image.save(shots + "/" + name + (page.window.width() > 500 ? "-quer" : "-hochkant") + ".png"));
        }
    }
};

} // namespace

TEST_F(MobeatzPulsePowerPageTest, SwitchesBetweenBandAndLoops) {
    const QString id = add(1, 3600, 75);
    Page page("TrainingsLayer.qml", properties({{"shownId", id}}), QSize(952, 2000));
    QTest::qWait(100);
    ASSERT_TRUE(shows(page, "curveChart"));
    EXPECT_FALSE(page["curveChart"]->property("loops").toBool()); // the band first
    EXPECT_TRUE(page.text("curveExplanation").contains("verschiebt den Puls um"));
    const int delay = page.text("delayNumber").section(' ', 0, 0).toInt();
    EXPECT_GT(delay, 20);
    EXPECT_LT(delay, 50);
    EXPECT_TRUE(page.text("pulseAtPowerNumber").endsWith(" bpm"));
    EXPECT_TRUE(page.text("dropNumber").endsWith(" %"));
    EXPECT_TRUE(page.text("dropText").contains("wie du die Belastung verteilt hast"));
    page.click("curveLoops");
    QTest::qWait(100);
    EXPECT_TRUE(page["curveChart"]->property("loops").toBool());
    EXPECT_TRUE(page.text("curveExplanation").contains("Schleifen"));
    page.click("curveBand");
    EXPECT_FALSE(page["curveChart"]->property("loops").toBool());
}

TEST_F(MobeatzPulsePowerPageTest, KeepsTheColorsOfTheTime) {
    const QString id = add(1, 3600, 75);
    const auto first = [](Page &page) {
        QVariant color;
        QMetaObject::invokeMethod(page["curveChart"], "colorAt", Q_RETURN_ARG(QVariant, color), Q_ARG(QVariant, 0));
        return color.value<QColor>().name().toStdString();
    };
    {
        Page page("TrainingsLayer.qml", properties({{"shownId", id}}), QSize(427, 2500));
        EXPECT_EQ("#5b7cff", first(page));
        EXPECT_TRUE(page.text("curveExplanation").contains("rote Punkte höher als blaue"));
        page.click("curveGold");
        EXPECT_EQ("#96602e", first(page));
        EXPECT_TRUE(page.text("curveExplanation").contains("helle Punkte höher als dunkle"));
    }
    Page page("TrainingsLayer.qml", properties({{"shownId", id}}), QSize(427, 2500));
    EXPECT_EQ("#96602e", first(page));
    page.click("curveRainbow");
    EXPECT_EQ("#5b7cff", first(page));
}

TEST_F(MobeatzPulsePowerPageTest, SaysWhyAValueIsMissing) {
    const auto shown = [&](const QString &id, const char *text) {
        Page page("TrainingsLayer.qml", properties({{"shownId", id}}), QSize(952, 2000));
        QTest::qWait(100);
        EXPECT_EQ("–", page.text("delayNumber").toStdString()) << id.toStdString();
        return page.text(text).toStdString();
    };
    const QString shortOne = add(1, 900, 75), steady = add(2, 1500, 75, 0, 0.8), tooShort = add(3, 200, 75);
    EXPECT_NE(std::string::npos, shown(shortOne, "delayText").find("Unter 20 Minuten"));
    EXPECT_NE(std::string::npos, shown(shortOne, "delayText").find("mit üblichen 40 Sekunden"));
    EXPECT_NE(std::string::npos, shown(shortOne, "dropText").find("20 Minuten"));
    EXPECT_NE(std::string::npos, shown(steady, "delayText").find("blieb fast gleich"));
    EXPECT_NE(std::string::npos, shown(steady, "pulseAtPowerText").find("rechnet nichts hoch"));
    EXPECT_EQ("–", shown(steady, "pulseAtPowerNumber"));
    EXPECT_NE(std::string::npos, shown(tooShort, "curveExplanation").find("reicht dieses Training nicht"));

    const QString noPulse = storeTraining(*store, now.addDays(-9), 1500, [](int) { return TrainingSecond{140, 0, 60, 6}; });
    Page page("TrainingsLayer.qml", properties({{"shownId", noPulse}}), portrait);
    QTest::qWait(50);
    EXPECT_FALSE(shows(page, "curvePanel"));
}

TEST_F(MobeatzPulsePowerPageTest, LaysTheBandsOfTrainingsOverEachOther) {
    const QString a = add(1, 7200, 70), b = add(9, 5400, 76), c = add(17, 7200, 82, 0.8), d = add(25, 6000, 90);
    const QString noPulse = storeTraining(*store, now.addDays(-30), 1500, [](int) { return TrainingSecond{140, 0, 60, 6}; });
    for (const QSize &size : {QSize(952, 1700), QSize(427, 2600)}) {
        Page page("ComparisonPage.qml", properties({{"tab", "compare"}, {"chosen", QStringList{a, b, c, d}}}), size);
        QTest::qWait(100);
        page.click("compareButton");
        ASSERT_TRUE(QTest::qWaitFor([&] { return shows(page, "comparedCourses"); }, 20000));
        QTest::qWait(100);
        EXPECT_TRUE(shows(page, "bandsChart"));
        for (const char *letter : {"bandLetter0", "bandLetter1", "bandLetter2", "bandLetter3"})
            EXPECT_TRUE(shows(page, letter)) << letter;
        EXPECT_FALSE(shows(page, "withoutBand"));
        picture(page, "baender");
    }
    Page page("ComparisonPage.qml", properties({{"tab", "compare"}, {"chosen", QStringList{a, noPulse}}}), QSize(952, 1700));
    QTest::qWait(100);
    page.click("compareButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shows(page, "comparedCourses"); }, 20000));
    QTest::qWait(100);
    EXPECT_TRUE(page.text("withoutBand").startsWith("Ohne Band: B."));
    EXPECT_TRUE(shows(page, "bandLetter0"));
    EXPECT_FALSE(shows(page, "bandLetter1"));
}

TEST_F(MobeatzPulsePowerPageTest, IsPictured) {
    QString id;
    for (int i = 0; i < 5; i++)
        id = add(37 - 9 * i, 3600 + 60 * i, 88 - 3 * i, 1 - 0.05 * i);
    store->comparison()->open();
    ASSERT_TRUE(QTest::qWaitFor([&] { return !store->comparison()->running(); }, 20000));
    for (const QSize &size : {QSize(952, 1500), QSize(427, 2500)}) {
        Page page("TrainingsLayer.qml", properties({{"shownId", id}}), size);
        picture(page, "kurve-band");
        page.click("curveLoops");
        picture(page, "kurve-schleifen");
        Page trends("ComparisonPage.qml", properties({}), size);
        QTest::qWait(100);
        EXPECT_EQ(0, textOf(trends["pulseAtPowerTrend"], "statement").indexOf("Puls bei 150 Watt −"));
        EXPECT_EQ(0, textOf(trends["dropTrend"], "statement").indexOf("Effizienzabfall"));
        picture(trends, "trends");
    }
    // As it is on the phone, at the curve
    for (const QSize &size : {landscape, portrait}) {
        Page page("TrainingsLayer.qml", properties({{"shownId", id}}), size);
        QTest::qWait(100);
        QQuickItem *panel = page["curvePanel"];
        for (QQuickItem *parent = panel->parentItem(); parent; parent = parent->parentItem())
            if (parent->inherits("QQuickFlickable"))
                parent->setProperty("contentY", panel->mapToItem(parent->property("contentItem").value<QQuickItem *>(), QPointF()).y());
        picture(page, "handy-kurve");
    }
}
