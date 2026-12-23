#include "Tools/testsettings.h"
#include "heartzones.h"
#include "page.h"
#include "screenshot.h"
#include "trainingfiles.h"
#include "trainingstore.h"

#include <cmath>
#include <gtest/gtest.h>
#include <memory>

namespace {

class MobeatzComparisonPageTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzComparisonPage")};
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
    /** Steady with some life in it. */
    QString add(int daysAgo, double power, double heart = 120, int seconds = 1500, const char *kind = "grundlage") {
        const QString id = storeTraining(*store, now.addDays(-daysAgo).addSecs(-7200), seconds, [=](int s) {
            const double wave = std::sin(s / 90.0 + daysAgo);
            const double climb = 1 - std::exp(-s / 150.0);
            return TrainingSecond{power + 9 * wave, 75 + (heart - 75) * climb + 3 * std::sin(s / 90.0 + daysAgo - 0.4), 62 + wave,
                                  double(6 + (s / 300) % 3 + daysAgo % 2)};
        });
        store->edit(id, {{"kind", QLatin1String(kind)}});
        return id;
    }
    QVariantMap properties(QVariantMap others = {}) {
        others["trainings"] = QVariant::fromValue(store.get());
        return others;
    }
    void compute() {
        store->comparison()->open();
        ASSERT_TRUE(QTest::qWaitFor([&] { return !store->comparison()->running(); }, 20000));
    }
    static bool shows(Page &page, const char *name) { return page[name] && page[name]->isVisible(); }
};

} // namespace

TEST_F(MobeatzComparisonPageTest, IsReachedFromTheListAndLeftStepByStep) {
    const QString a = add(1, 120), b = add(3, 130);
    compute();
    Page layer("TrainingsLayer.qml", properties({{"listOpen", true}}), portrait);
    QTest::qWait(100);
    layer.click("comparisonButton");
    QTest::qWait(100);
    ASSERT_TRUE(shows(layer, "comparisonPage"));
    layer.click("tab-compare");
    QTest::qWait(50);
    EXPECT_FALSE(layer["compareButton"]->isEnabled());
    layer.click(qPrintable("candidate-" + a));
    layer.click(qPrintable("candidate-" + b));
    ASSERT_TRUE(layer["compareButton"]->isEnabled());
    layer.click("compareButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shows(layer, "comparedCourses"); }, 20000));
    EXPECT_EQ("25:00", layer.text("cell-0-0").toStdString());
    EXPECT_EQ(QString::number(qRound(store->info(b).averagePower)), layer.text("cell-1-1"));
    EXPECT_FALSE(shows(layer, "notComparable"));

    const auto back = [&] { QMetaObject::invokeMethod(layer.item.data(), "goBack"); QTest::qWait(50); };
    back(); // to the choice
    EXPECT_FALSE(shows(layer, "comparedCourses"));
    EXPECT_TRUE(shows(layer, "compareButton"));
    back();
    EXPECT_FALSE(shows(layer, "comparisonPage"));
    EXPECT_TRUE(shows(layer, "trainingsPage"));
}

TEST_F(MobeatzComparisonPageTest, TakesFourTrainingsAtMost) {
    QStringList ids;
    for (int day = 1; day <= 5; day++)
        ids.append(add(day, 120, 120, 400));
    Page page("ComparisonPage.qml", properties({{"tab", "compare"}}), portrait);
    QTest::qWait(100);
    for (const QString &id : ids)
        page.click(qPrintable("candidate-" + id));
    EXPECT_EQ(ids.mid(0, 4), page.item->property("chosen").toStringList());
    page.click(qPrintable("candidate-" + ids[1])); // off again
    EXPECT_EQ(QStringList({ids[0], ids[2], ids[3]}), page.item->property("chosen").toStringList());
}

TEST_F(MobeatzComparisonPageTest, WarnsWhenTrainingsAreNotComparable) {
    const QString a = add(1, 120), b = add(3, 130, 120, 1500, "locker");
    Page page("ComparisonPage.qml", properties({{"tab", "compare"}, {"chosen", QStringList{a, b}}}), landscape);
    QTest::qWait(100);
    page.click("compareButton");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shows(page, "comparedCourses"); }, 20000));
    EXPECT_TRUE(shows(page, "notComparable"));
}

TEST_F(MobeatzComparisonPageTest, ShowsTrendsAndBestValues) {
    Page page("ComparisonPage.qml", properties(), portrait);
    QTest::qWait(50);
    EXPECT_TRUE(shows(page, "noGroups"));
    for (int i = 0; i < 4; i++)
        add(31 - 10 * i, 120 + 3 * i);
    ASSERT_TRUE(QTest::qWaitFor([&] { return store->figures().size() == 4 && !store->comparison()->running(); }, 20000));
    QTest::qWait(50);
    EXPECT_FALSE(shows(page, "noGroups"));
    const auto statement = [&](const char *trend) { return textOf(page[trend], "statement").toStdString(); };
    EXPECT_EQ(0u, statement("efficiencyTrend").find("Effizienz +")) << statement("efficiencyTrend");
    EXPECT_EQ(0u, statement("powerTrend").find("Leistung bei Puls 1")) << statement("powerTrend");
    EXPECT_EQ("25:00", page.text("bestValue-longest"));
}

TEST_F(MobeatzComparisonPageTest, IsPictured) {
    QStringList ids;
    const double powers[] = {118, 121, 119, 125, 124, 128, 131};
    for (int i = 0; i < 7; i++)
        ids.prepend(add(39 - 6 * i, powers[i], 122 + i % 3, 2700 - 120 * (i % 3)));
    const QString intervals = add(5, 150, 142, 1800, "intervall");
    add(12, 146, 141, 1800, "intervall");
    add(8, 100, 105, 1200, "");
    store->edit(ids[0], {{"name", "Sonntag mit Musik"}});
    for (int i = 0; i < 6; i++) // the second one was skipped
        store->set(ids[i + (i > 0)], {{"heart_recovery", 31 - i - i % 2}});
    compute();
    Screenshot screenshot;
    const QUrl url(QStringLiteral("qrc:/mobeatz/qml/ComparisonPage.qml"));
    EXPECT_TRUE(screenshot.save(url, "trends", properties()));
    EXPECT_TRUE(screenshot.save(url, "erklaerung", properties({{"tab", "rules"}})));
    EXPECT_TRUE(screenshot.save(url, "vergleich-auswahl", properties({{"tab", "compare"}, {"chosen", QStringList(ids.mid(0, 3))}})));
    EXPECT_TRUE(screenshot.save(QUrl(QStringLiteral("qrc:/mobeatz/qml/TrainingsLayer.qml")), "liste", properties({{"listOpen", true}})));
    // Whole pages, longer than the screen
    for (const QSize &size : {QSize(952, 940), QSize(427, 1900)}) {
        for (const char *tab : {"trends", "compare"}) {
            Page page("ComparisonPage.qml", properties({{"tab", tab}, {"chosen", QStringList{ids[0], ids[3], ids[6], intervals}}}), size);
            if (tab == std::string("compare")) {
                QTest::qWait(100);
                page.click("compareButton");
                ASSERT_TRUE(QTest::qWaitFor([&] { return shows(page, "comparedCourses"); }, 20000));
            }
            QTest::qWait(500);
            const QString name = QStringLiteral("%1-ganz-%2").arg(QLatin1String(tab), size.width() > 500 ? "quer" : "hochkant");
            const QString shots = qEnvironmentVariable("MOBEATZ_SHOTS");
            if (!shots.isEmpty()) {
                EXPECT_TRUE(page.window.grabWindow().save(shots + "/" + name + ".png"));
            }
        }
    }
}
