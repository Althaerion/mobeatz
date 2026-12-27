#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "mobeatzapp.h"
#include "resumestate.h"
#include "shell.h"
#include "statictrainer.h"
#include "trainingfiles.h"

#include <QDir>
#include <gtest/gtest.h>

namespace {

const QSize landscape(952, 427), portrait(427, 952);

/** The question of Fortsetzen on the page of the devices, after a crash. */
class MobeatzResumeQuestionTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzResumeQuestion")};
    QTemporaryDir folder, qz;
    QScopedPointer<bluetooth> manager;
    QScopedPointer<TrainingStore> store;
    QScopedPointer<MobeatzApp> app;

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/wizard_done"), true);
        settings.qsettings.setValue(QStringLiteral("mobeatz/weight_reminder_days"), 0);
        settings.qsettings.sync();
        settings.activate();
    }
    /** A crash so many minutes ago, after 45 minutes of training. */
    void crash(int minutesAgo, bool simulated = false) {
        const int seconds = 45 * 60;
        const QDateTime begin = QDateTime::fromSecsSinceEpoch(QDateTime::currentSecsSinceEpoch() - minutesAgo * 60 - seconds);
        {
            TrainingStore before(folder.path(), qz.path());
            StaticTrainer trainer(100, 120, 60, 6);
            trainer.setProperty(LiveState::simulatedProperty, simulated);
            LiveState live;
            ResumeState state;
            state.machine = ELLIPTICAL;
            state.trainer = QStringLiteral("Testgerät");
            for (int second = 0; second < seconds; second += seconds - 1) {
                trainer.setSeconds(second);
                live.update(&trainer);
                before.track(live, QString(), trainer.evaluation.changes(), QString(),
                             begin.addSecs(second).toMSecsSinceEpoch(), state.toString());
            }
            QTest::qWait(20); // the clock of the file system is some ms behind
            writeTraining(qz.filePath("0QZ-backup-x.fit"), trainingLines(begin, seconds));
            QTest::qWait(20);
        }
        manager.reset(new bluetooth(false, QString(), true, true, 200, true, false, 4, 1.0, false));
        store.reset(new TrainingStore(folder.path(), qz.path()));
        app.reset(new MobeatzApp(manager.data()));
        app->devices()->problemOfPhone = [] { return QString(); };
        app->setTrainings(store.data());
    }
    static bool asks(const Shell &shell) { return shell["questionText"] != nullptr; }
    static void picture(Shell &shell, const char *name) {
        QTest::qWait(300);
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            shell.window.grabWindow().save(QDir(qEnvironmentVariable("MOBEATZ_SHOTS")).filePath(QLatin1String(name)));
    }
};

TEST_F(MobeatzResumeQuestionTest, NewTrainingKeepsWhatWasCutOff) {
    crash(5);
    Shell shell(*app, landscape), upright(*app, portrait);
    ASSERT_TRUE(QTest::qWaitFor([&] { return asks(shell) && asks(upright); }, 5000));
    EXPECT_TRUE(shell.text("questionText").contains("45:00 trainiert"));
    EXPECT_TRUE(shell.text("questionText").contains("Testgerät"));
    picture(shell, "fortsetzen-frage-quer.png");
    picture(upright, "fortsetzen-frage-hochkant.png");
    for (const Shell *one : {&shell, &upright}) { // both are as easy to reach
        const QQuickItem *first = (*one)["answer1"], *second = (*one)["answer2"];
        ASSERT_TRUE(first && second);
        EXPECT_EQ(first->width(), second->width());
        EXPECT_EQ(first->height(), second->height());
        EXPECT_GE(second->height(), 48);
        const QRectF window(0, 0, one->window.width(), one->window.height());
        EXPECT_TRUE(window.contains(second->mapRectToScene(QRectF(0, 0, second->width(), second->height()))));
    }
    EXPECT_FALSE(QMetaObject::invokeMethod(shell.item.data(), "goBack") && !asks(shell)) << "it needs an answer";
    shell.click("answer2");
    ASSERT_TRUE(QTest::qWaitFor([&] { return !asks(shell) && !asks(upright); }, 2000));
    ASSERT_EQ(1, store->all().size());
    EXPECT_EQ(45 * 60, store->all().at(0).seconds);
    QTest::qWait(500);
    EXPECT_FALSE(asks(shell)) << "only once";
    EXPECT_FALSE(app->resume()->waiting());
}

TEST_F(MobeatzResumeQuestionTest, ToGoOnItWaitsForTheTrainer) {
    crash(5);
    Shell shell(*app, landscape), upright(*app, portrait);
    ASSERT_TRUE(QTest::qWaitFor([&] { return asks(shell); }, 5000));
    shell.click("answer1");
    ASSERT_TRUE(QTest::qWaitFor([&] { return !asks(shell) && shell["devicesNotice"]->isVisible(); }, 2000));
    EXPECT_TRUE(app->resume()->waiting());
    EXPECT_EQ(1, store->all().size());
    EXPECT_FALSE(shell["summaryPage"]);
    picture(shell, "fortsetzen-wartet-quer.png");
    picture(upright, "fortsetzen-wartet-hochkant.png");
}

TEST_F(MobeatzResumeQuestionTest, WhatCannotGoOnIsAskedForAsBefore) {
    crash(61);
    Shell shell(*app, landscape);
    ASSERT_TRUE(QTest::qWaitFor([&] { return asks(shell); }, 5000));
    EXPECT_TRUE(shell.text("questionText").contains("Die App wurde während eines Trainings beendet"));
    EXPECT_EQ(0, store->all().size());
    shell.click("answer1");
    ASSERT_TRUE(QTest::qWaitFor([&] { return shell["summaryPage"] != nullptr; }, 2000));
    EXPECT_EQ(1, store->all().size());
}

} // namespace
