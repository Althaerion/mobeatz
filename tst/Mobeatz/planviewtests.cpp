#include "evaluationstate.h"
#include "page.h"
#include "plantraining.h"
#include "viewchecks.h"

namespace {

class MobeatzPlanViewTest : public PlanTraining {
  protected:
    EvaluationState evaluation;
    QVariantMap properties() {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)},
                {QStringLiteral("evaluation"), QVariant::fromValue(&evaluation)}};
    }
    void loadIntervals() {
        load({{1, {section(300, PlanSection::Resistance, 6)}},
              {5, {section(120, PlanSection::Resistance, 14), section(120, PlanSection::Resistance, 7)}},
              {1, {section(300, PlanSection::Resistance, 5)}}});
    }
};

TEST_F(MobeatzPlanViewTest, ShowsTheSectionInTheViewAndSkipsIt) {
    loadIntervals();
    begin();
    run(230);
    Page page("LiveFrame.qml", properties(), landscape);
    ASSERT_TRUE(page["planPanel"]->isVisible());
    EXPECT_EQ(QStringLiteral("Abschnitt 1 von 12"), page.text("planTitle"));
    EXPECT_EQ(QStringLiteral("Stufe 6"), page.text("planTargetText"));
    EXPECT_EQ(QStringLiteral("noch 1:10"), page.text("planRest"));
    EXPECT_EQ(QStringLiteral("danach Stufe 14"), page.text("planNextText"));
    EXPECT_EQ(QStringLiteral("Bitte selbst einstellen"), page.text("planHint"));

    page.click("skipButton");
    run(1);
    EXPECT_EQ(QStringLiteral("Abschnitt 2 von 12"), page.text("planTitle"));

    plan.abort();
    EXPECT_FALSE(page["planPanel"]->isVisible());
    EXPECT_FALSE(page["skipButton"]->isVisible());
    EXPECT_FALSE(page["comingSections"]->isVisible());
}

TEST_F(MobeatzPlanViewTest, ShowsNothingWithoutAPlan) {
    trainer->advance(100);
    live.update(trainer);
    Page page("LiveFrame.qml", properties(), portrait);
    EXPECT_FALSE(page["planPanel"]->isVisible());
    EXPECT_FALSE(page["skipButton"]->isVisible());
}

TEST_F(MobeatzPlanViewTest, KeepsThePanelApartFromTheOtherParts) {
    loadIntervals();
    begin();
    run(400);
    for (const auto &[size, extra] : {std::pair(landscape, false), {portrait, false}, {landscape, true}, {portrait, true},
                                      {QSize(788, 427), true}, {QSize(427, 840), true}}) { // beside or above the bar of the resistance
        switchExtraFields(settings.qsettings, extra);
        Page page("LiveFrame.qml", properties(), size);
        QTest::qWait(50);
        const auto box = [&](const char *name) {
            QQuickItem *item = page[name];
            return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        };
        const QRectF panel = box("planPanel");
        EXPECT_TRUE(QRectF(QPointF(0, 0), size).contains(panel));
        EXPECT_GT(panel.width(), 140);
        for (const char *name : {"fieldTime", "fieldMain", "field0", "field1", "field2", "sun", "controls"})
            EXPECT_FALSE(panel.intersects(box(name))) << name << " of " << size.width() << (extra ? " with extra fields" : "");
        EXPECT_FALSE(box("controls").intersects(box("sun"))) << size.width();
        EXPECT_FALSE(box("controls").intersects(box("fieldMain"))) << size.width();
        EXPECT_FALSE(box("skipButton").intersects(box("pauseButton"))) << size.width();
    }
}

// The views without a panel use the field of the training time
TEST_F(MobeatzPlanViewTest, EveryOtherViewShowsTheRemainingTimeAndTheTargets) {
    loadIntervals();
    begin();
    run(400);
    for (const char *id : {"orbit", "ladder", "poster", "core", "mountains", "map", "cycling", "comic", "horizont"}) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(id));
        for (const auto &[size, extra] : {std::pair(landscape, false), {portrait, false}, {landscape, true}, {portrait, true},
                                          {QSize(788, 427), true}, {QSize(427, 840), true}}) {
            switchExtraFields(settings.qsettings, extra);
            Page page("LiveFrame.qml", properties(), size);
            QTest::qWait(50);
            EXPECT_EQ(QStringLiteral("0:20"), page.text("fieldTime")) << id;
            EXPECT_EQ(QStringLiteral("Stufe 14, dann Stufe 7"), textOf(page["fieldTime"], "label")) << id;
            EXPECT_FALSE(findItem(page["fieldTime"], QStringLiteral("label"))->property("truncated").toBool()) << id << " " << size.width();
            EXPECT_TRUE(page["skipButton"]->isVisible());
            const auto box = [&](const char *name) {
                QQuickItem *item = page[name];
                return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            };
            for (const char *name : {"controls", "field0", "field1", "field2", "field3"})
                if (page[name]) // not every view has a fourth one
                    EXPECT_FALSE(box("fieldTime").intersects(box(name))) << id << " " << name << " " << size.width();
            plan.abort();
            EXPECT_EQ(QStringLiteral("6:40"), page.text("fieldTime")) << id;
            live.clear();
            loadIntervals();
            begin();
            run(400);
        }
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")), QStringLiteral("vorgabe-") + QLatin1String(id), properties());
    }
}

// The color of the part of the section that is over grows from the left. The texts stay readable on it
TEST_F(MobeatzPlanViewTest, ThePosterDarkensWithTheSection) {
    loadIntervals();
    begin();
    run(75); // a quarter of 5 minutes
    settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QStringLiteral("poster"));
    settings.qsettings.sync();
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", properties(), size);
        QTest::qWait(50);
        ASSERT_TRUE(page["sectionProgress"]);
        EXPECT_TRUE(page["sectionProgress"]->isVisible());
        EXPECT_NEAR(size.width() * 0.25, page["sectionProgress"]->width(), size.width() * 0.01);
        switchExtraFields(settings.qsettings, true);
        Page more("LiveFrame.qml", properties(), size);
        QTest::qWait(50);
        const QImage image = more.window.grabWindow(); // down to the edge, also behind the extra fields
        const int bottom = image.height() - 4;
        EXPECT_LT(qGray(image.pixel(4, bottom)), qGray(image.pixel(image.width() - 4, bottom)) - 3) << size.width();
        switchExtraFields(settings.qsettings, false);
    }
    plan.abort();
    Page page("LiveFrame.qml", properties(), landscape);
    EXPECT_FALSE(page["sectionProgress"]->isVisible());
}

TEST_F(MobeatzPlanViewTest, Screenshots) {
    const QUrl frame(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml"));
    loadIntervals();
    begin();
    run(400);
    EXPECT_TRUE(Screenshot().save(frame, QStringLiteral("landschaft-vorgabe-selbst"), properties()));
    control.allow(ResistanceControl::Plan);
    run(8);
    EXPECT_TRUE(Screenshot().save(frame, QStringLiteral("landschaft-vorgabe-app-stellt"), properties()));
    load({{1, {section(60, PlanSection::Zone, 2), section(30, PlanSection::Power, 180), section(40, PlanSection::Cadence, 80)}}});
    program->restart();
    run(30);
    EXPECT_TRUE(Screenshot().save(frame, QStringLiteral("landschaft-vorgabe-ziele"), properties()));
    run(140);
    EXPECT_TRUE(Screenshot().save(frame, QStringLiteral("landschaft-vorgabe-fertig"), properties()));
}

} // namespace
