#include "Tools/testsettings.h"
#include "appfunctions.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "livestate.h"
#include "page.h"
#include "screenshot.h"
#include "statictrainer.h"

#include <QJSValue>

// Display fields of the views: long press, swap, assign, reset. Tested with the landscape in its frame
class MobeatzFieldTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzFields")};
    LiveState live;
    MobeatzFieldTest() {
        settings.qsettings.clear();
        settings.qsettings.sync();
        settings.activate();
        QStringList all; // with every metric
        for (const AppFunction &function : AppFunctions::table())
            all << function.id;
        AppFunctions().select(all);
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
    /** Font size of a Text after it was shrunk to the width. */
    static int shownSize(QQuickItem *text) {
        return text->property("fontInfo").value<QJSValue>().property(QStringLiteral("pixelSize")).toInt();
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

TEST_F(MobeatzFieldTest, SwapsTwoFields) {
    Page page("LiveFrame.qml", properties(), landscape);
    hold(page, "fieldMain");
    page.click("field2");
    EXPECT_EQ(QStringLiteral("efficiency"), metricOf(page, "fieldMain"));
    EXPECT_EQ(QStringLiteral("power"), metricOf(page, "field2"));
    EXPECT_EQ(live.metric(QStringLiteral("power"))->text(), page.text("field2"));
    // The next tap selects again, a tap on the same field takes it back
    page.click("field0");
    page.click("field0");
    page.click("field1");
    EXPECT_EQ(QStringLiteral("cadence"), metricOf(page, "field0"));
    EXPECT_EQ(QStringLiteral("resistance"), metricOf(page, "field1"));
    page.click("fieldTime");
    EXPECT_EQ(QStringLiteral("elapsed"), metricOf(page, "field1"));
}

TEST_F(MobeatzFieldTest, MovingTheFingerSelectsNothing) {
    Page page("LiveFrame.qml", properties(), landscape);
    hold(page, "field0");
    const QPoint start = center(page, "field1");
    QTest::mousePress(&page.window, Qt::LeftButton, Qt::NoModifier, start);
    for (int x = 10; x <= 40; x += 10)
        QTest::mouseMove(&page.window, start + QPoint(x, 0));
    QTest::mouseRelease(&page.window, Qt::LeftButton, Qt::NoModifier, start + QPoint(40, 0));
    EXPECT_EQ(QStringLiteral("cadence"), metricOf(page, "field0"));
    EXPECT_EQ(QStringLiteral("resistance"), metricOf(page, "field1"));
}

TEST_F(MobeatzFieldTest, AssignsAnyMetricToAField) {
    Page page("LiveFrame.qml", properties(), portrait);
    hold(page, "field1");
    page.click("pickButton");
    // All metrics are offered
    for (QObject *metric : live.metrics()) {
        const QByteArray name = "choice_" + metric->property("id").toString().toUtf8();
        ASSERT_TRUE(page[name.constData()]) << name.constData();
        EXPECT_TRUE(page[name.constData()]->isVisible()) << name.constData();
    }
    page.click("choice_averagePower");
    EXPECT_EQ(QStringLiteral("averagePower"), metricOf(page, "field1"));
    EXPECT_FALSE(page["choice_averagePower"]);
    EXPECT_TRUE(configuring(page));
}

TEST_F(MobeatzFieldTest, FindsMetricsByNameLabelAndGroup) {
    Page page("LiveFrame.qml", properties(), landscape);
    hold(page, "field1");
    page.click("pickButton");
    const auto found = [&](const char *text) {
        page["searchText"]->setProperty("text", QString::fromUtf8(text));
        QStringList ids;
        for (QObject *metric : live.metrics()) {
            const QString id = metric->property("id").toString();
            if (page[("choice_" + id.toUtf8()).constData()])
                ids << id;
        }
        return ids;
    };
    EXPECT_EQ(QStringList({QStringLiteral("pace")}), found("Zeit pro"));
    EXPECT_EQ(QStringList({QStringLiteral("efficiency")}), found(" w PRO schlag "));
    EXPECT_EQ(QStringList({QStringLiteral("elevation")}), found("höhengewinn"));
    EXPECT_TRUE(found("körper").contains(QStringLiteral("skinTemperature")));
    EXPECT_TRUE(findItem(page.item.data(), QStringLiteral("group_Körper")));
    EXPECT_FALSE(page["group_Leistung"]);
    EXPECT_FALSE(page["nothingFound"]->isVisible());
    EXPECT_EQ(QStringList(), found("xyz"));
    EXPECT_TRUE(page["nothingFound"]->isVisible());
    EXPECT_EQ(live.metrics().size(), found("").size());
    page.click("cancelButton");
    EXPECT_EQ(QStringLiteral("resistance"), metricOf(page, "field1"));
}

TEST_F(MobeatzFieldTest, LeavesOutMetricsOfFunctionsThatAreOff) {
    AppFunctions functions;
    functions.select({"elliptical", "heartBelt"});
    Page page("LiveFrame.qml", properties(), portrait);
    hold(page, "field0");
    page.click("pickButton");
    QTest::qWait(50);
    page.click("choice_averageHeart");
    page.click("doneButton");
    EXPECT_EQ(QStringLiteral("averageHeart"), metricOf(page, "field0"));

    functions.select({"elliptical"});
    emit live.metric("averageHeart")->changed(); // MobeatzApp does it
    EXPECT_EQ(QStringLiteral("cadence"), metricOf(page, "field0"));
    hold(page, "field0");
    page.click("pickButton");
    QTest::qWait(50);
    EXPECT_FALSE(page["choice_averageHeart"]);
    EXPECT_TRUE(page["choice_power"]);
    page.click("cancelButton");
    page.click("doneButton");

    functions.select({"elliptical", "heartBelt"});
    emit live.metric("averageHeart")->changed();
    EXPECT_EQ(QStringLiteral("averageHeart"), metricOf(page, "field0"));
}

TEST_F(MobeatzFieldTest, RemembersEachViewAndOrientationOnItsOwn) {
    QVariantMap two = properties();
    const auto view = [](const char *id) {
        return QVariantMap{{QStringLiteral("id"), QLatin1String(id)},
                           {QStringLiteral("name"), QLatin1String(id)},
                           {QStringLiteral("source"), QStringLiteral("LandscapeView.qml")}};
    };
    two.insert(QStringLiteral("views"), QVariantList{view("landscape"), view("other")});
    {
        Page page("LiveFrame.qml", two, landscape);
        hold(page, "field0");
        page.click("field1");
        EXPECT_EQ(QStringLiteral("resistance"), metricOf(page, "field0"));
        // Turning the phone: the other assignment, nothing is selected any more
        page.click("field0");
        page.window.resize(portrait);
        page.item->setSize(portrait);
        QTest::qWait(50);
        EXPECT_EQ(QStringLiteral("cadence"), metricOf(page, "field0"));
        page.click("field2");
        EXPECT_EQ(QStringLiteral("cadence"), metricOf(page, "field0"));
        page.click("field1");
        EXPECT_EQ(QStringLiteral("efficiency"), metricOf(page, "field1"));
    }
    settings.qsettings.sync();
    {
        Page again("LiveFrame.qml", two, landscape);
        EXPECT_EQ(QStringLiteral("resistance"), metricOf(again, "field0"));
        EXPECT_EQ(QStringLiteral("cadence"), metricOf(again, "field1"));
        EXPECT_EQ(QStringLiteral("efficiency"), metricOf(again, "field2"));
    }
    {
        Page upright("LiveFrame.qml", two, portrait);
        EXPECT_EQ(QStringLiteral("cadence"), metricOf(upright, "field0"));
        EXPECT_EQ(QStringLiteral("efficiency"), metricOf(upright, "field1"));
    }
    settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("other"));
    settings.qsettings.sync();
    Page other("LiveFrame.qml", two, landscape);
    ASSERT_EQ(QStringLiteral("other"), other.item->property("currentView").toString());
    EXPECT_EQ(QStringLiteral("cadence"), metricOf(other, "field0"));
}

TEST_F(MobeatzFieldTest, ResetsOneFieldOrAllOfThem) {
    Page page("LiveFrame.qml", properties(), landscape);
    hold(page, "field0");
    EXPECT_FALSE(page["resetButton"]->isEnabled());
    page.click("field1");
    page.click("field2");
    page.click("fieldMain");
    // cadence <-> resistance, efficiency <-> power
    page.click("field0");
    EXPECT_EQ(QStringLiteral("Feld zurücksetzen"), page.text("resetButton"));
    page.click("resetButton");
    EXPECT_EQ(QStringLiteral("cadence"), metricOf(page, "field0"));
    EXPECT_EQ(QStringLiteral("cadence"), metricOf(page, "field1"));
    EXPECT_FALSE(page["resetButton"]->isEnabled());
    page.click("field0"); // nothing selected
    EXPECT_EQ(QStringLiteral("Alle zurücksetzen"), page.text("resetButton"));
    page.click("resetButton");
    EXPECT_EQ(QStringLiteral("resistance"), metricOf(page, "field1"));
    EXPECT_EQ(QStringLiteral("efficiency"), metricOf(page, "field2"));
    EXPECT_EQ(QStringLiteral("power"), metricOf(page, "fieldMain"));
    EXPECT_FALSE(page["resetButton"]->isEnabled());
}

TEST_F(MobeatzFieldTest, FallsBackToTheStandardWhenTheStoredMetricIsUnknown) {
    for (const char *stored : {R"({"bottom1":"gone","bottom2":"heart"})", "{broken", "null", "[1]", "7"}) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/fields/landscape/landscape"), QString::fromLatin1(stored));
        settings.qsettings.sync();
        Page page("LiveFrame.qml", properties(), landscape);
        EXPECT_EQ(QStringLiteral("cadence"), metricOf(page, "field0")) << stored;
        EXPECT_EQ(stored[1] == '"' ? QStringLiteral("heart") : QStringLiteral("resistance"), metricOf(page, "field1")) << stored;
        hold(page, "field0"); // and stays usable
        page.click("field2");
        EXPECT_EQ(QStringLiteral("efficiency"), metricOf(page, "field0")) << stored;
    }
}

// Every metric in every field, with the longest value it can reach
TEST_F(MobeatzFieldTest, EveryMetricFitsIntoEveryField) {
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", properties(), size);
        for (const char *name : {"fieldTime", "fieldMain", "field0", "field1", "field2"}) {
            QQuickItem *field = page[name];
            QQuickItem *number = findItem(field, QStringLiteral("number"));
            QQuickItem *label = findItem(field, QStringLiteral("label"));
            ASSERT_TRUE(number && label);
            for (QObject *metric : live.metrics()) {
                const QString id = metric->property("id").toString();
                field->setProperty("standard", id);
                ASSERT_EQ(id, field->property("metricId").toString());
                for (const char *text : {"1:23:45", "12345,67"}) {
                    number->setProperty("text", QString::fromLatin1(text));
                    QTest::qWait(1);
                    EXPECT_LE(number->property("contentWidth").toReal(), field->width()) << name << " " << qPrintable(id);
                    EXPECT_GE(shownSize(number), 18) << name;
                }
                EXPECT_FALSE(label->property("truncated").toBool()) << name << " " << qPrintable(id);
                EXPECT_GE(shownSize(label), 13) << name << " " << qPrintable(id);
                EXPECT_LE(label->property("contentWidth").toReal(), field->width()) << name << " " << qPrintable(id);
            }
        }
    }
}

// The time stands there without its name. Another metric in its place needs one
TEST_F(MobeatzFieldTest, NamesAMetricThatIsNotTheStandardOfItsField) {
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", properties(), size);
        QQuickItem *label = findItem(page["fieldTime"], QStringLiteral("label"));
        ASSERT_TRUE(label);
        EXPECT_FALSE(label->isVisible());
        hold(page, "fieldTime");
        page.click("field2");
        page.click("doneButton");
        EXPECT_TRUE(label->isVisible());
        EXPECT_EQ(QStringLiteral("W pro Schlag"), label->property("text").toString());
        const auto box = [&](const char *name) {
            QQuickItem *item = page[name];
            return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        };
        EXPECT_FALSE(box("fieldTime").intersects(box("fieldMain")));
        EXPECT_FALSE(box("fieldTime").intersects(box("controls")));
    }
}

TEST_F(MobeatzFieldTest, NothingCoversAFieldDuringTheConfiguration) {
    for (const QSize &size : {landscape, portrait}) {
        QVariantMap inset = properties(); // camera and system bars
        const int left = size == landscape ? 60 : 0, top = size == landscape ? 0 : 60;
        inset.insert(QStringLiteral("insetLeft"), left);
        inset.insert(QStringLiteral("insetTop"), top);
        inset.insert(QStringLiteral("insetBottom"), 24);
        Page page("LiveFrame.qml", inset, size);
        hold(page, "field0");
        const auto box = [&](const char *name) {
            QQuickItem *item = page[name];
            return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        };
        const QRectF free = QRectF(QPointF(0, 0), size).adjusted(left, top, 0, 0);
        for (const char *name : {"fieldTime", "fieldMain", "field0", "field1", "field2"}) {
            EXPECT_TRUE(free.contains(box(name))) << name << " " << size.width();
            EXPECT_FALSE(box("fieldPanel").intersects(box(name))) << name << " " << size.width();
        }
        EXPECT_LE(box("doneButton").bottom(), size.height() - 24);
    }
}

// The back key of Android goes one step back instead of leaving the app
TEST_F(MobeatzFieldTest, TheBackKeyClosesTheListAndThenTheConfiguration) {
    QVariantMap moving = properties();
    moving[QStringLiteral("reducedMotion")] = false;
    Page page("LiveFrame.qml", moving, portrait);
    hold(page, "field0");
    QTest::qWait(300);
    page.click("pickButton");
    page.click("searchText"); // takes the keys
    QTest::keyClick(&page.window, Qt::Key_Back);
    EXPECT_FALSE(page["searchText"]);
    EXPECT_TRUE(configuring(page));
    QTest::keyClick(&page.window, Qt::Key_Back);
    EXPECT_FALSE(configuring(page));
}

// ---- Pictures to look at, see tools/mobeatz/test.sh shots

TEST_F(MobeatzFieldTest, ScreenshotsOfTheConfiguration) {
    const auto save = [](Page &page, const char *name) {
        QTest::qWait(300);
        const QImage image = page.window.grabWindow();
        const bool upright = image.height() > image.width();
        EXPECT_EQ((upright ? portrait : landscape) * Screenshot::pixelRatio, image.size());
        const QString folder = qEnvironmentVariable("MOBEATZ_SHOTS");
        if (!folder.isEmpty()) {
            EXPECT_TRUE(image.save(QStringLiteral("%1/%2-%3.png").arg(
                folder, QLatin1String(name), upright ? QStringLiteral("hochkant") : QStringLiteral("quer"))));
        }
    };
    for (const QSize &size : {landscape, portrait}) {
        settings.qsettings.clear();
        settings.qsettings.sync();
        Page page("LiveFrame.qml", properties(), size);
        hold(page, "field1");
        save(page, "felder-gewaehlt");
        page.click("pickButton");
        save(page, "felder-auswahl");
        page["searchText"]->setProperty("text", QStringLiteral("zeit"));
        save(page, "felder-suche");
        page.click("choice_moving");
        page.click("field2");
        page.click("fieldTime");
        page.click("fieldMain");
        page.click("field0");
        save(page, "felder-getauscht");
        page.click("doneButton");
        save(page, "felder-fertig");
    }
    StaticTrainer trainer(888, 188, 188, 72);
    trainer.setSeconds(5025);
    live.update(&trainer);
    for (const QSize &size : {landscape, portrait}) {
        settings.qsettings.clear();
        settings.qsettings.sync();
        Page longest("LiveFrame.qml", properties(), size);
        hold(longest, "fieldMain");
        longest.click("fieldTime");
        longest.click("field0");
        longest.click("pickButton");
        longest["searchText"]->setProperty("text", QStringLiteral("trainingszeit"));
        longest.click("choice_elapsed");
        longest.click("field2");
        longest.click("pickButton");
        longest["searchText"]->setProperty("text", QStringLiteral("trainingszeit"));
        longest.click("choice_elapsed");
        save(longest, "felder-lange-zeiten");
    }
}
