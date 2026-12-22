#include "evaluationstate.h"
#include "ellipticalsimulation.h"
#include "plantraining.h"
#include "trainingfiles.h"
#include "viewchecks.h"

namespace {

/** The template in the views: its line, and the gap beside the watts. */
class MobeatzTemplateViewTest : public PlanTraining {
  protected:
    QTemporaryDir folder;
    TrainingStore store{folder.path()};
    EvaluationState evaluation;

    QVariantMap properties() {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)},
                {QStringLiteral("evaluation"), QVariant::fromValue(&evaluation)},
                {QStringLiteral("templates"), true},
                {QStringLiteral("reducedMotion"), true}};
    }
    void choose(int seconds, const std::function<TrainingSecond(int)> &second) {
        const QString id = storeTraining(store, QDateTime::currentDateTime().addDays(-1), seconds, second);
        ASSERT_TRUE(live.templateTraining()->load(store.load(id)));
    }
    /** The simulated training, a little weaker. */
    void chooseSimulated(int seconds) {
        EllipticalSimulation simulation;
        simulation.restart();
        choose(seconds, [&](int) {
            simulation.advance(false);
            return TrainingSecond{simulation.power() * 0.85, simulation.heart() + 4, simulation.cadence(), simulation.resistance()};
        });
    }
    void show(const char *view) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
        settings.qsettings.sync();
    }
    /** Trains with values that stay the same. */
    void trainSteadily(int seconds) {
        StaticTrainer steady(200, 100, 60, 7);
        for (int i = 1; i <= seconds; i++) {
            steady.setSeconds(i);
            live.update(&steady);
        }
    }
    static QRectF box(Page &page, const char *name) {
        QQuickItem *item = page[name];
        EXPECT_TRUE(item) << name;
        return item ? item->mapRectToScene(QRectF(0, 0, item->width(), item->height())) : QRectF();
    }
    static QColor pixel(Page &page, const QPointF &point) {
        const QImage image = page.window.grabWindow();
        return image.pixelColor((point * image.width() / double(page.window.width())).toPoint());
    }
    /** The brightest and the darkest pixel up to 2 above or below. */
    static QPair<int, int> brightness(Page &page, const QPointF &point) {
        int most = 0, least = 255;
        for (double y = -2; y <= 2; y += 0.5) {
            const int now = pixel(page, point + QPointF(0, y)).lightness();
            most = qMax(most, now);
            least = qMin(least, now);
        }
        return {least, most};
    }
};

TEST_F(MobeatzTemplateViewTest, SaysTheGapBesideTheWattsInEveryViewWithTheLine) {
    choose(900, [](int) { return TrainingSecond{150, 100, 60, 6}; });
    trainSteadily(300);
    for (const char *view : {"landscape", "orbit", "ladder"}) {
        show(view);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", properties(), size);
            const bool sun = qstrcmp(view, "landscape") == 0;
            QQuickItem *power = page[sun ? "fieldMain" : "field0"], *efficiency = page[sun ? "field2" : "field3"];
            EXPECT_EQ(QStringLiteral("Watt, +50 zur Vorlage"), textOf(power, "label")) << view;
            EXPECT_EQ(QStringLiteral("Effizienz +33,3 %"), textOf(efficiency, "label")) << view;
            for (QQuickItem *field : {power, efficiency})
                EXPECT_FALSE(findItem(field, QStringLiteral("label"))->property("truncated").toBool()) << view << size.width();
            live.templateTraining()->clear();
            live.update(trainer);
            EXPECT_EQ(QStringLiteral("Watt"), textOf(power, "label")) << view;
            choose(900, [](int) { return TrainingSecond{150, 100, 60, 6}; });
            trainSteadily(301);
            trainSteadily(300);
        }
    }
}

// Below the own ridge it is a light line on it, and it goes on beyond the current second
TEST_F(MobeatzTemplateViewTest, LandscapeDrawsTheLineInThePastAndAhead) {
    choose(400, [](int) { return TrainingSecond{120, 100, 60, 6}; });
    trainSteadily(300);
    Page page("LiveFrame.qml", properties(), landscape);
    QTest::qWait(100);
    QQuickItem *view = page["landscapeView"];
    ASSERT_TRUE(page["templateLine"] && page["templateLine"]->isVisible());
    const double ground = view->property("groundY").toDouble(), room = view->property("powerRoom").toDouble();
    const double y = ground - 120 * room / view->property("powerScale").toDouble();
    const double now = view->property("nowX").toDouble(), scale = now / 300;
    for (const double second : {-200., -100., 80.})
        EXPECT_GT(brightness(page, {now + second * scale, y}).second, 200) << second;
    // The own ridge below and above the line
    EXPECT_LT(pixel(page, {now - 200 * scale, y + 8}).lightness(), 100);
    EXPECT_LT(pixel(page, {now - 200 * scale, y - 8}).lightness(), 100);
    // Its end: only the sky, the same as higher up
    EXPECT_NEAR(pixel(page, {now + 120 * scale, y - 6}).lightness(), brightness(page, {now + 120 * scale, y}).first, 12);

    live.templateTraining()->clear();
    QTest::qWait(50);
    EXPECT_FALSE(page["templateLine"]->isVisible());
    EXPECT_LT(brightness(page, {now - 200 * scale, y}).second, 100);
}

TEST_F(MobeatzTemplateViewTest, LandscapeKeepsLinePanelAndComingSectionsApart) {
    choose(1200, [](int second) { return TrainingSecond{second < 700 ? 300. : 200., 120, 60, 6}; });
    load({{1, {section(300, PlanSection::Power, 300)}}, {3, {section(120, PlanSection::Resistance, 20)}}}); // now the highest panel
    begin();
    run(400);
    // The last two: beside the bar of the pulse control. With a real trainer its button is under the others
    for (const QSize &size : {landscape, portrait, QSize(788, 427), QSize(427, 840)}) {
        trainer->setProperty(LiveState::simulatedProperty, size.width() != 952);
        live.update(trainer);
        Page page("LiveFrame.qml", properties(), size);
        QTest::qWait(100);
        ASSERT_TRUE(page["templateLine"] && page["templateLine"]->isVisible());
        const QRectF line = box(page, "templateArea"), panel = box(page, "planPanel"), coming = box(page, "comingSections");
        EXPECT_GT(line.height(), 100);
        EXPECT_GT(coming.height(), size.width() == 952 ? 11 : 25); // flat under the button of the devices
        EXPECT_FALSE(line.intersects(panel)) << size.width();
        EXPECT_FALSE(line.intersects(coming)) << size.width();
        EXPECT_FALSE(panel.intersects(coming)) << size.width();
        // The highest point of the course is within its area
        const QQuickItem *view = page["landscapeView"];
        EXPECT_GE(view->property("powerScale").toDouble(), 300);
    }
}

TEST_F(MobeatzTemplateViewTest, OrbitDrawsTheWholeTemplateOnce) {
    show("orbit");
    choose(2700, [](int) { return TrainingSecond{130, 100, 60, 6}; }); // longer than the usual round
    trainSteadily(300);
    Page page("LiveFrame.qml", properties(), landscape);
    QTest::qWait(100);
    EXPECT_NEAR(40, page["hand"]->rotation(), 0.01); // 300 of 2700 seconds
    QQuickItem *view = page["orbitView"], *core = page["core"];
    const double inner = view->property("coreRadius").toDouble(), outer = view->property("radius").toDouble();
    const QPointF center = core->mapToScene(QPointF(core->width() / 2, core->height() / 2));
    const auto lightest = [&](double degrees) {
        int most = 0;
        for (double off = -2; off <= 2; off += 0.5) {
            const double radius = inner + 130 / 260. * (outer - inner) + off, angle = qDegreesToRadians(degrees);
            most = qMax(most, pixel(page, center + QPointF(qSin(angle) * radius, -qCos(angle) * radius)).lightness());
        }
        return most;
    };
    for (const double degrees : {90., 200., 350.})
        EXPECT_GT(lightest(degrees), 130) << degrees;
    live.templateTraining()->clear();
    QTest::qWait(100);
    EXPECT_LT(lightest(200), 60);
    EXPECT_NEAR(60, page["hand"]->rotation(), 0.01);
}

TEST_F(MobeatzTemplateViewTest, LadderDrawsThePulseDashed) {
    show("ladder");
    choose(600, [](int) { return TrainingSecond{130, 140, 60, 6}; });
    trainSteadily(300);
    Page page("LiveFrame.qml", properties(), landscape);
    QTest::qWait(100);
    QVariant y;
    QMetaObject::invokeMethod(page["ladderView"], "heartY", Q_RETURN_ARG(QVariant, y), Q_ARG(QVariant, 140));
    const QRectF past = box(page, "past");
    const QImage image = page.window.grabWindow();
    const double scale = image.width() / double(landscape.width());
    const auto dark = [&](const QImage &picture) {
        int count = 0;
        for (double x = past.left() + 20; x < past.right() - 20; x++)
            count += picture.pixelColor((QPointF(x, y.toDouble()) * scale).toPoint()).lightness() < 110;
        return count / (past.width() - 40);
    };
    EXPECT_NEAR(0.5, dark(image), 0.15);
    live.templateTraining()->clear();
    QTest::qWait(100);
    EXPECT_NEAR(0, dark(page.window.grabWindow()), 0.02);
}

TEST_F(MobeatzTemplateViewTest, KeepsTheButtonsApart) {
    load({{4, {section(300, PlanSection::Resistance, 6)}}});
    begin();
    run(400);
    for (const char *view : {"landscape", "orbit", "ladder", "poster", "core", "mountains", "map"}) {
        show(view);
        for (const QSize &size : {landscape, portrait, QSize(788, 427), QSize(427, 840)}) {
            Page page("LiveFrame.qml", properties(), size);
            QTest::qWait(50);
            EXPECT_GE(box(page, "fieldTime").width(), size.width() == 788 ? 75 : 60) << view;
            const QVector<const char *> buttons{"templateButton", "skipButton", "evaluationButton", "pauseButton"};
            for (int i = 0; i < buttons.size(); i++) {
                EXPECT_TRUE(page[buttons.at(i)]->isVisible());
                EXPECT_TRUE(box(page, "controls").adjusted(-1, -1, 1, 1).contains(box(page, buttons.at(i)))) << buttons.at(i);
                for (int k = 0; k < i; k++)
                    EXPECT_FALSE(box(page, buttons.at(i)).intersects(box(page, buttons.at(k)))) << view << size.width();
            }
            for (const char *part : {"fieldTime", "field0", "sun", "planPanel", "zoneName"})
                for (const char *button : {"templateButton", "skipButton", "evaluationButton", "pauseButton", "badge"})
                    if (page[part] && page[part]->isVisible())
                        EXPECT_FALSE(box(page, button).intersects(box(page, part)))
                            << view << " " << part << " " << button << size.width();
        }
    }
}

TEST_F(MobeatzTemplateViewTest, Screenshots) {
    const QUrl frame(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml"));
    chooseSimulated(1500);
    trainer->clearStats();
    for (int i = 0; i < 700; i++) {
        trainer->advance(1);
        live.update(trainer);
    }
    for (const auto &[view, name] : QVector<QPair<const char *, const char *>>{
             {"landscape", "vorlage-landschaft"}, {"orbit", "vorlage-orbit"}, {"ladder", "vorlage-leiter"}}) {
        show(view);
        EXPECT_TRUE(Screenshot().save(frame, QLatin1String(name), properties()));
    }
    show("landscape");
    live.clear();
    load({{1, {section(300, PlanSection::Resistance, 6)}},
          {5, {section(120, PlanSection::Resistance, 14), section(120, PlanSection::Resistance, 7)}}});
    begin();
    run(400);
    EXPECT_TRUE(Screenshot().save(frame, QStringLiteral("vorlage-landschaft-vorgabe"), properties()));
    chooseSimulated(250); // over before the training
    run(1);
    EXPECT_TRUE(Screenshot().save(frame, QStringLiteral("vorlage-landschaft-zu-ende"), properties()));
}

} // namespace
