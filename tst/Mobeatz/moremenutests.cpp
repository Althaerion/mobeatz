#include "appfunctions.h"
#include "bodydata.h"
#include "evaluationstate.h"
#include "plantraining.h"
#include "pulseforecast.h"
#include "viewchecks.h"

namespace {

const QVector<const char *> allViews{"landscape", "orbit", "poster", "core", "mountains", "ladder", "map", "cycling", "comic", "horizont"};

/** What the frame shows over every view during a training, and what lies under "Mehr". */
class MobeatzMoreMenuTest : public PlanTraining {
  protected:
    EvaluationState evaluation;
    StaticTrainer steady{150, 130, 60, 8};
    LiveState state;

    MobeatzMoreMenuTest() {
        BodyData().saveFtp(QStringLiteral("200")); // else Cycling has a button for it
        steady.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("11:22:33:44:55:66")), QStringLiteral("MX-AS 1234"), 0);
        steady.setSeconds(100);
        state.update(&steady);
    }
    QVariantMap with(LiveState &live) {
        return {{QStringLiteral("live"), QVariant::fromValue(&live)},
                {QStringLiteral("evaluation"), QVariant::fromValue(&evaluation)},
                {QStringLiteral("templates"), true},
                {QStringLiteral("reducedMotion"), true}};
    }
    void showView(const char *view) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
        settings.qsettings.sync();
    }
    static void openMore(Page &page) {
        page.click("moreButton");
        QTest::qWait(50);
    }
    static bool shown(const Page &page, const char *name) { return page[name] && page[name]->isVisible(); }
    /** Names of all buttons on the screen, sorted. */
    static QStringList buttons(QQuickItem *item) {
        if (!item->isVisible())
            return {};
        QStringList all;
        if (item->inherits("QQuickAbstractButton"))
            all << item->objectName();
        for (QQuickItem *child : item->childItems())
            all += buttons(child);
        all.sort();
        return all;
    }
    static QStringList texts(QQuickItem *item) {
        if (!item->isVisible())
            return {};
        QStringList all{item->property("text").toString()};
        for (QQuickItem *child : item->childItems())
            all += texts(child);
        return all;
    }
};

} // namespace

TEST_F(MobeatzMoreMenuTest, EveryViewHasOnlyPauseAndMore) {
    for (const char *view : allViews) {
        showView(view);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", with(state), size);
            QTest::qWait(50);
            EXPECT_EQ(QStringList({"moreButton", "pauseButton"}), buttons(page.item.data())) << view << " " << size.width();
            EXPECT_EQ(QStringLiteral("Mehr"), page.text("moreButton"));
            EXPECT_FALSE(shown(page, "badge")) << view;
            for (const QString &text : texts(page.item.data()))
                EXPECT_FALSE(text.contains(QStringLiteral("MX-AS"))) << view << " " << qPrintable(text);
        }
    }
}

TEST_F(MobeatzMoreMenuTest, APlanCanBeSkippedDirectly) {
    load({{2, {section(300, PlanSection::Resistance, 6)}}});
    begin();
    run(10);
    for (const char *view : allViews) {
        showView(view);
        for (const QSize &size : {landscape, portrait}) {
            Page page("LiveFrame.qml", with(live), size);
            QTest::qWait(50);
            EXPECT_EQ(QStringList({"moreButton", "pauseButton", "skipButton"}), buttons(page.item.data())) << view << " " << size.width();
        }
    }
}

TEST_F(MobeatzMoreMenuTest, HintsOnlyWhenSomethingIsMissingOrDifferent) {
    const auto hint = [this](bool storageFull = false) {
        QVariantMap properties = with(state);
        properties[QStringLiteral("storageFull")] = storageFull;
        Page page("LiveFrame.qml", properties, portrait);
        return shown(page, "badge") ? page.text("badge") : QString();
    };
    EXPECT_EQ(QString(), hint());
    EXPECT_EQ(QStringLiteral("Speicher voll"), hint(true));
    steady.setHeart(0);
    state.update(&steady);
    EXPECT_EQ(QStringLiteral("Kein Puls"), hint());
    steady.setHeart(130);
    steady.setProperty(LiveState::simulatedProperty, true);
    state.update(&steady);
    EXPECT_EQ(QStringLiteral("Simuliert"), hint());
    steady.online = false;
    state.update(&steady);
    EXPECT_EQ(QStringLiteral("Keine Verbindung"), hint());
}

// Who trains without a belt and has switched it off does not miss the pulse
TEST_F(MobeatzMoreMenuTest, NoHintForAPulseNobodyWants) {
    steady.setHeart(0);
    state.update(&steady);
    AppFunctions functions;
    functions.switchOff(QStringLiteral("heartBelt"));
    ASSERT_FALSE(AppFunctions::isMetricVisible(QStringLiteral("heart")));
    Page page("LiveFrame.qml", with(state), landscape);
    EXPECT_FALSE(shown(page, "badge"));
}

// The long press is not the only way to the fields and the effect
TEST_F(MobeatzMoreMenuTest, MoreLeadsToTheFieldsOfTheViewAndAllItsButtonsFit) {
    for (const QSize &size : {landscape, portrait, QSize(736, 427), QSize(427, 815)}) {
        QVariantMap properties = with(state);
        properties[QStringLiteral("insetTop")] = 52;
        properties[QStringLiteral("insetBottom")] = 24;
        Page page("LiveFrame.qml", properties, size);
        openMore(page);
        page.click("fieldsButton");
        QTest::qWait(50);
        EXPECT_FALSE(shown(page, "moreMenu"));
        EXPECT_EQ(QStringLiteral("Anzeigefelder"), page.text("panelTitle")); // none chosen yet
        for (const char *button : {"pickButton", "resetButton", "extraButton", "effectButton", "doneButton"}) {
            ASSERT_TRUE(shown(page, button)) << button;
            EXPECT_TRUE(QRectF(QPointF(0, 0), size).contains(boxOf(page[button]))) << button << " " << size.width() << "x" << size.height();
            EXPECT_GE(page[button]->height(), 48) << button;
        }
        QTest::keyClick(&page.window, Qt::Key_Back);
        EXPECT_FALSE(shown(page, "effectButton")) << size.width();
    }
}

TEST_F(MobeatzMoreMenuTest, MoreLeadsToEverythingElse) {
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", with(state), size);
        for (const char *entry : {"evaluationButton", "devicesButton", "templateButton", "comparisonButton"})
            EXPECT_FALSE(shown(page, entry)) << entry;
        const QVector<QPair<const char *, const char *>> entries{{"devicesButton", SIGNAL(devicesClicked())},
                                                                 {"templateButton", SIGNAL(templateClicked())},
                                                                 {"comparisonButton", SIGNAL(comparisonClicked())}};
        for (const auto &[button, signal] : entries) {
            QSignalSpy clicked(page.item.data(), signal);
            openMore(page);
            page.click(button);
            EXPECT_EQ(1, clicked.count()) << button;
            EXPECT_FALSE(shown(page, "moreMenu")) << button; // the training is there again
        }
        for (const auto &[button, source] : QVector<std::pair<const char *, const char *>>{
                 {"viewsButton", "ViewsPage.qml"}, {"announcementsButton", "AnnouncementsPage.qml"}}) {
            QSignalSpy requested(page.item.data(), SIGNAL(pageRequested(QString)));
            openMore(page);
            page.click(button);
            ASSERT_EQ(1, requested.count()) << button;
            EXPECT_EQ(QLatin1String(source), requested.first().first().toString());
            EXPECT_FALSE(shown(page, "moreMenu")) << button;
        }
        openMore(page);
        page.click("evaluationButton");
        EXPECT_FALSE(shown(page, "moreMenu"));
        EXPECT_TRUE(shown(page, "evaluationPage"));
    }
}

TEST_F(MobeatzMoreMenuTest, OffersOnlyWhatThereIs) {
    QVariantMap properties = with(state);
    properties.remove(QStringLiteral("evaluation"));
    properties[QStringLiteral("templates")] = false;
    showView("poster"); // has no time axis
    Page page("LiveFrame.qml", properties, landscape);
    openMore(page);
    EXPECT_TRUE(shown(page, "devicesButton"));
    for (const char *entry : {"evaluationButton", "templateButton", "comparisonButton", "timeWindow300"})
        EXPECT_FALSE(shown(page, entry)) << entry;
}

TEST_F(MobeatzMoreMenuTest, ClosesWithTheBackButtonAndATapBeside) {
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", with(state), size);
        EXPECT_FALSE(page.item->property("canGoBack").toBool());
        openMore(page);
        EXPECT_TRUE(page.item->property("canGoBack").toBool());
        QMetaObject::invokeMethod(page.item.data(), "goBack");
        EXPECT_FALSE(shown(page, "moreMenu"));
        openMore(page);
        QTest::mouseClick(&page.window, Qt::LeftButton, Qt::NoModifier, QPoint(20, size.height() - 20));
        EXPECT_FALSE(shown(page, "moreMenu"));
        EXPECT_FALSE(page.item->property("canGoBack").toBool());
    }
}

// Below the status bar, beside the camera, and on the narrow page beside the bar of the resistance. With everything
// the list can hold
TEST_F(MobeatzMoreMenuTest, StaysOnTheScreen) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/musicBeat"), true);
    settings.qsettings.sync();
    LiveState everything; // knows the functions that are on now
    everything.update(&steady);
    PulseForecast forecast; // with a level bar
    for (const QSize &size : {landscape, portrait, QSize(736, 427), QSize(427, 815)}) {
        QVariantMap properties = with(everything);
        properties[QStringLiteral("forecast")] = QVariant::fromValue<QObject *>(&forecast);
        properties[QStringLiteral("insetTop")] = 52;
        properties[QStringLiteral("insetRight")] = size.width() > size.height() ? 52 : 0;
        properties[QStringLiteral("insetBottom")] = 24;
        properties[QStringLiteral("simulatedLevel")] = 7;
        Page page("LiveFrame.qml", properties, size);
        openMore(page);
        const QRectF free = QRectF(QPointF(0, 0), size).adjusted(0, 52, -properties[QStringLiteral("insetRight")].toInt(), -24);
        for (const char *entry : {"timeWindow60", "timeWindow0", "templateButton", "comparisonButton", "evaluationButton", "devicesButton",
                                  "fieldsButton", "viewsButton", "announcementsButton", "musicBeatButton", "simulatedLevel",
                                  "forecast_bar", "forecast_strip", "forecast_off"}) {
            EXPECT_TRUE(shown(page, entry)) << entry;
            EXPECT_TRUE(free.contains(boxOf(page[entry]))) << entry << " " << size.width();
            EXPECT_GE(page[entry]->height(), 48) << entry;
        }
    }
}

TEST_F(MobeatzMoreMenuTest, Screenshots) {
    const QUrl frame(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml"));
    trainer->setPaused(false);
    train(live, *trainer, 700);
    trainer->setProperty(LiveState::simulatedProperty, false); // as with a real trainer, without a hint
    live.update(trainer);
    for (const char *view : allViews) {
        showView(view);
        EXPECT_TRUE(Screenshot().save(frame, QStringLiteral("ruhig-") + QLatin1String(view), with(live)));
    }
    showView("landscape");
    QVariantMap open = with(live);
    open[QStringLiteral("moreOpen")] = true;
    EXPECT_TRUE(Screenshot().save(frame, QStringLiteral("mehr"), open));
    for (const char *view : allViews) {
        showView(view);
        EXPECT_TRUE(Screenshot().save(frame, QStringLiteral("kein-puls-") + QLatin1String(view), [this] {
            steady.setHeart(0);
            state.update(&steady);
            return with(state);
        }()));
    }
    live.clear();
    load({{4, {section(300, PlanSection::Resistance, 6)}}});
    begin();
    run(400);
    trainer->setProperty(LiveState::simulatedProperty, true);
    live.update(trainer);
    for (const char *view : allViews) {
        showView(view);
        EXPECT_TRUE(Screenshot().save(frame, QStringLiteral("vorgabe-simuliert-") + QLatin1String(view), with(live)));
    }
}
