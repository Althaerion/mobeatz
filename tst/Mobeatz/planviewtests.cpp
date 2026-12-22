#include "evaluationstate.h"
#include "page.h"
#include "plantraining.h"
#include "screenshot.h"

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
    for (const QSize &size : {landscape, portrait}) {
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
            EXPECT_FALSE(panel.intersects(box(name))) << name << " of " << size.width();
        EXPECT_FALSE(box("controls").intersects(box("sun"))) << size.width();
        EXPECT_FALSE(box("controls").intersects(box("fieldMain"))) << size.width();
        EXPECT_FALSE(box("skipButton").intersects(box("evaluationButton"))) << size.width();
    }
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
