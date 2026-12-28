#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "heartzones.h"
#include "mobeatzapp.h"
#include "screenshot.h"
#include "shell.h"
#include "simulatedbike.h"
#include "statictrainer.h"
#include "trainingfiles.h"
#include "viewchecks.h"

#include <QDir>
#include <QQmlPropertyMap>
#include <memory>

namespace {

/** The FTP on the screen: the suggestion of a higher one and the way to the bike. */
class MobeatzFtpViewTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzFtpView")};
    QTemporaryDir folder;
    std::unique_ptr<bluetooth> manager;
    std::unique_ptr<TrainingStore> store;
    std::unique_ptr<MobeatzApp> app;

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.setValue(HeartZones::ageKey, 38);
        settings.qsettings.setValue(HeartZones::maximumKey, 185);
        settings.qsettings.sync();
        settings.activate();
        manager = std::make_unique<bluetooth>(false, QString(), true, true, 200, true, false, 4, 1.0, false);
        manager->homeformLoaded = true;
        store = std::make_unique<TrainingStore>(folder.path());
        app = std::make_unique<MobeatzApp>(manager.get());
        app->setTrainings(store.get());
        app->functions()->skip();
        app->body()->save("82", "180", "", "200");
    }
    static bool shows(const Shell &shell, const char *name) {
        return QTest::qWaitFor([&] { return shell[name] && shell[name]->isVisible(); }, 3000);
    }
    static bool hidden(const Shell &shell, const char *name) { return !shell[name] || !shell[name]->isVisible(); }
    /** What a finger does before a tap further down. */
    static void scrollTo(Shell &shell, const char *name) {
        QTest::qWait(50);
        QQuickItem *flickable = shell[name];
        ASSERT_TRUE(flickable) << name;
        while (flickable && !flickable->inherits("QQuickFlickable"))
            flickable = flickable->parentItem();
        ASSERT_TRUE(flickable);
        const double y = shell[name]->mapToItem(flickable, QPointF()).y() + flickable->property("contentY").toDouble();
        const double end = flickable->property("contentHeight").toDouble() - flickable->height();
        flickable->setProperty("contentY", qBound(0.0, y - 40, qMax(0.0, end)));
        QTest::qWait(50);
    }
    /** Starts a training at the simulated bike and opens "Mehr", "FTP". */
    void openCard(Shell &shell) {
        app->startSimulation(true);
        ASSERT_TRUE(QTest::qWaitFor([&] { return shell.item->property("running").toBool(); }, 3000));
        shell.click("moreButton");
        shell.click("ftpEntryButton");
        ASSERT_TRUE(shows(shell, "ftpCard"));
    }
    /** Ends a ride with 260 W for 20 minutes, as if a real bike had recorded it. */
    void finishRide() {
        StaticTrainer trainer(200, 140, 90, 30);
        LiveState live;
        trainer.setPaused(false);
        for (int second = 0; second < 2; second++) {
            trainer.setSeconds(second);
            live.update(&trainer);
            store->track(live, QStringLiteral("ride.qzraw"));
        }
        const QString file = folder.filePath(QStringLiteral("export.fit"));
        qfit::save(file, trainingLines(QDateTime::currentDateTime().addSecs(-7200), 1800, [](int second) {
            return TrainingSecond{second < 1200 ? 260.0 : 100.0, 140, 90, 30};
        }), BIKE);
        ASSERT_FALSE(store->finish(file).isEmpty());
    }
};

TEST_F(MobeatzFtpViewTest, WithoutTheFunctionTheCardSaysNothingAboutTheBike) {
    Shell shell(*app, landscape);
    openCard(shell);
    EXPECT_TRUE(hidden(shell, "ftpTransfer"));
    EXPECT_TRUE(hidden(shell, "ftpSuggestion"));
    shell.click("ftpCardAccept");
    EXPECT_TRUE(QTest::qWaitFor([&] { return hidden(shell, "ftpCard"); }, 3000));
    app->stopSimulation();
}

TEST_F(MobeatzFtpViewTest, OnlyABikeHasTheEntry) {
    Shell shell(*app, landscape);
    app->startSimulation(false);
    ASSERT_TRUE(QTest::qWaitFor([&] { return shell.item->property("running").toBool(); }, 3000));
    shell.click("moreButton");
    ASSERT_TRUE(shows(shell, "moreMenu"));
    EXPECT_TRUE(hidden(shell, "ftpEntryButton"));
    app->stopSimulation();
}

TEST_F(MobeatzFtpViewTest, TheSimulatedBikeGetsTheFtpWhenItConnectsAndTheNewOneAfterATap) {
    app->functions()->switchOn(QStringLiteral("ftpTransfer"));
    for (const QSize &size : {landscape, portrait}) {
        const int ftp = size == landscape ? 240 : 170;
        app->body()->saveFtp("300");
        Shell shell(*app, size);
        openCard(shell);
        ASSERT_TRUE(shows(shell, "ftpTransferButton"));
        EXPECT_TRUE(shell.text("ftpTransferResult").startsWith("Dein FTP ist unterwegs zum Rad."))
            << qPrintable(shell.text("ftpTransferResult"));
        EXPECT_FALSE(shell["ftpTransferButton"]->isEnabled());
        auto *bike = static_cast<SimulatedBike *>(manager->device());
        bike->pressResistance(45);
        ASSERT_TRUE(QTest::qWaitFor([&] { return app->ftpTransfer()->state() == QStringLiteral("taken"); }, 25000))
            << qPrintable(app->ftpTransfer()->result());
        EXPECT_EQ("Übernommen: Das Rad rechnet jetzt mit etwa 300 W.", shell.text("ftpTransferResult"));
        EXPECT_EQ("Gesendet wird: FTP 300 W, Alter 38, Gewicht 82 kg, Maximalpuls 185.", shell.text("ftpTransferContents"));

        shell.type("ftpCardField", QString::number(ftp));
        scrollTo(shell, "ftpCardAccept");
        shell.click("ftpCardAccept");
        QTest::qWait(300);
        EXPECT_TRUE(shows(shell, "ftpCard")) << "the way to the bike is still here";
        EXPECT_TRUE(shell.text("ftpTransferContents").contains(QStringLiteral("FTP %1 W").arg(ftp)));
        EXPECT_EQ(1, bike->answers()) << "not sent by entering it";
        scrollTo(shell, "ftpTransferButton");
        shell.click("ftpTransferButton");
        ASSERT_TRUE(shows(shell, "ftpTransferGap")) << "the training is running";
        scrollTo(shell, "ftpTransferCancel");
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            shell.window.grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS"))
                .filePath(size == landscape ? QStringLiteral("ftp-luecke-quer.png") : QStringLiteral("ftp-luecke-hochkant.png")));
        shell.click("ftpTransferCancel");
        EXPECT_TRUE(hidden(shell, "ftpTransferGap"));
        EXPECT_EQ("taken", app->ftpTransfer()->state());
        scrollTo(shell, "ftpTransferButton");
        shell.click("ftpTransferButton");
        ASSERT_TRUE(shows(shell, "ftpTransferGap"));
        scrollTo(shell, "ftpTransferButton");
        shell.click("ftpTransferButton");
        EXPECT_NE("taken", app->ftpTransfer()->state());
        EXPECT_FALSE(shell["ftpTransferButton"]->isEnabled());
        EXPECT_TRUE(hidden(shell, "ftpTransferGap"));
        ASSERT_TRUE(QTest::qWaitFor([&] { return app->ftpTransfer()->state() == QStringLiteral("taken"); }, 25000))
            << qPrintable(app->ftpTransfer()->result());
        EXPECT_EQ(QStringLiteral("Übernommen: Das Rad rechnet jetzt mit etwa %1 W.").arg(ftp), shell.text("ftpTransferResult"));
        EXPECT_EQ(2, bike->answers());
        app->stopSimulation();
        QTest::qWait(300);
    }
}

TEST_F(MobeatzFtpViewTest, TheSummaryAsksForAYes) {
    Shell shell(*app, portrait);
    finishRide();
    ASSERT_TRUE(shows(shell, "summaryPage"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return !hidden(shell, "ftpSuggestion"); }, 20000));
    EXPECT_TRUE(shell.text("ftpSuggestionText").contains("(260 W am ")) << qPrintable(shell.text("ftpSuggestionText"));
    EXPECT_TRUE(shell.text("ftpSuggestionText").endsWith("sind 247 W. Eingetragen sind 200 W."));
    EXPECT_EQ("200", app->body()->ftp());
    shell.click("ftpSuggestionAccept");
    QTest::qWait(50);
    EXPECT_EQ("247", app->body()->ftp());
    EXPECT_TRUE(hidden(shell, "ftpSuggestion"));
}

TEST_F(MobeatzFtpViewTest, ANoChangesNothing) {
    Shell shell(*app, landscape);
    finishRide();
    ASSERT_TRUE(QTest::qWaitFor([&] { return !hidden(shell, "ftpSuggestion"); }, 20000));
    shell.click("ftpSuggestionDecline");
    QTest::qWait(50);
    EXPECT_EQ("200", app->body()->ftp());
    EXPECT_TRUE(hidden(shell, "ftpSuggestion"));
}

/** Stands in for FtpTransfer and FtpSuggestion in the pictures. */
struct Shown : QQmlPropertyMap {
    Shown(std::initializer_list<std::pair<const char *, QVariant>> values) {
        for (const auto &[name, value] : values)
            insert(QLatin1String(name), value);
    }
};

TEST_F(MobeatzFtpViewTest, IsPictured) {
    const QUrl card(QStringLiteral("qrc:/mobeatz/qml/FtpCard.qml"));
    const QVariant body = QVariant::fromValue(app->body());
    Shown bike{{"offered", true}, {"possible", true}, {"obstacle", ""}, {"state", "taken"},
               {"contents", QStringLiteral("FTP 240 W, Alter 38, Gewicht 82 kg, Maximalpuls 185")},
               {"result", QStringLiteral("Übernommen: Das Rad rechnet jetzt mit etwa 240 W.")}};
    bike.insert(QStringLiteral("interrupts"), true);
    Shown underWay{{"offered", true}, {"possible", true}, {"obstacle", ""}, {"state", "checking"},
                   {"contents", QStringLiteral("FTP 240 W, Alter 38, Gewicht 82 kg, Maximalpuls 185")},
                   {"result", QStringLiteral("Dein FTP ist unterwegs zum Rad. Tritt kräftig, dann prüft die App, ob das Rad ihn übernimmt.")}};
    Shown other{{"offered", true}, {"possible", false}, {"obstacle", ""}, {"state", ""}, {"contents", ""}, {"result", ""}};
    Shown suggestion{{"watts", 247}, {"current", 200}, {"best", 260}, {"date", QDateTime(QDate(2026, 12, 20), QTime(18, 0))}};
    const auto of = [](QObject &object) { return QVariant::fromValue<QObject *>(&object); };
    EXPECT_TRUE(Screenshot().save(card, "ftp-ans-rad", {{"body", body}, {"transfer", of(bike)}}));
    EXPECT_TRUE(Screenshot().save(card, "ftp-unterwegs", {{"body", body}, {"transfer", of(underWay)}}));
    EXPECT_TRUE(Screenshot().save(card, "ftp-ohne-icg-dienst", {{"body", body}, {"transfer", of(other)}}));
    EXPECT_TRUE(Screenshot().save(card, "ftp-vorschlag", {{"body", body}, {"suggestion", of(suggestion)}}));
}

} // namespace
