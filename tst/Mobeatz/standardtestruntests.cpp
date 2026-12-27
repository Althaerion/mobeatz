#include "standardtests.h"

#include "plantraining.h"
#include "trainerdriver.h"
#include "trainingfiles.h"

#include <QThread>

namespace {

/** Tests on the simulated trainer, stored as homeform does it. */
class MobeatzStandardTestRunTest : public PlanTraining {
  protected:
    QTemporaryDir folder;
    TrainingStore store{folder.path()};
    StandardTests tests;
    QList<SessionLine> lines;
    QDateTime start = QDateTime(QDate(2026, 11, 1), QTime(18, 0));

    MobeatzStandardTestRunTest() { tests.setStore(&store); }

    void choose(int level) { ASSERT_TRUE(plan.load(StandardTest::plan(level))); }
    void beginTraining() {
        begin();
        lines.clear();
    }
    void train(int seconds) {
        for (int i = 0; i < seconds; i++) {
            run(1);
            tests.update(live, trainer, now);
            store.track(live, QString(), trainer->evaluation.changes());
            if (!trainer->isPaused())
                lines.append(trainingLines(start.addSecs(lines.size()), 1, [this](int) {
                    return TrainingSecond{trainer->wattsMetric().value(), trainer->currentHeart().value(),
                                          trainer->currentCadence().value(), trainer->currentResistance().value()};
                }));
        }
    }
    /** Ends the training as homeform::Stop(), returns its id. The next one is a week later. */
    QString stop() {
        if (program)
            program->clearRows();
        trainer->setPaused(true);
        const QString id = store.finish(writeTraining(folder.filePath(QStringLiteral("export.fit")), lines));
        train(1);
        start = start.addDays(7);
        return id;
    }
    /** A whole test, the app sets the level. rpm: of the person. */
    QString wholeTest(int level, double rpm = 65) {
        choose(level);
        beginTraining();
        trainer->setPerson(rpm, 40);
        control.allow(ResistanceControl::Plan);
        train(1830);
        return stop();
    }
    std::string reasons(const QString &id) {
        return tests.result(id)[QStringLiteral("reasons")].toStringList().join(QLatin1Char('|')).toStdString();
    }
    std::string said(const QString &id, const char *key) {
        return tests.result(id)[QLatin1String(key)].toString().toStdString();
    }
};

TEST_F(MobeatzStandardTestRunTest, StoresAWholeTestAndSaysHowItWent) {
    const QString id = wholeTest(12);
    EXPECT_TRUE(tests.isTest(id));
    EXPECT_EQ(QStringLiteral("test"), store.info(id).kind);
    const QVariantMap result = tests.result(id);
    EXPECT_EQ("", reasons(id));
    EXPECT_TRUE(result[QStringLiteral("counts")].toBool());
    EXPECT_EQ(12, result[QStringLiteral("level")].toInt());
    EXPECT_TRUE(result[QStringLiteral("levelReported")].toBool());
    EXPECT_NEAR(65 * (0.8 + 0.15 * 12), result[QStringLiteral("power")].toDouble(), 3) << "without warming up";
    EXPECT_NEAR(result[QStringLiteral("power")].toDouble() / result[QStringLiteral("heart")].toDouble(),
                result[QStringLiteral("efficiency")].toDouble(), 0.001);
    EXPECT_GT(result[QStringLiteral("heartRise")].toDouble(), 0);
    EXPECT_EQ("Der erste gewertete Test unter diesen Bedingungen. Ab dem nächsten steht hier der Vergleich.",
              said(id, "comparison"));
}

TEST_F(MobeatzStandardTestRunTest, ARecoveredTestIsStillATest) {
    QTemporaryDir other;
    choose(12);
    beginTraining();
    {
        TrainingStore crashed(other.path(), other.path());
        for (int i = 0; i < 300; i++) {
            train(1);
            crashed.track(live, QString(), {}, tests.run().toString());
        }
        QThread::msleep(20);
        writeTraining(other.filePath(QStringLiteral("0QZ-backup-x.fit")), lines);
    }
    TrainingStore store(other.path(), other.path());
    StandardTests later;
    later.setStore(&store);
    store.recover();
    ASSERT_EQ(1, store.all().size());
    EXPECT_EQ(QStringLiteral("test"), store.all().at(0).kind);
    EXPECT_TRUE(later.isTest(store.all().at(0).id));
}

TEST_F(MobeatzStandardTestRunTest, ComparesTwoTestsAtTheSameLevel) {
    const QString first = wholeTest(12, 60), second = wholeTest(12, 75);
    EXPECT_EQ("", reasons(first));
    EXPECT_EQ("", reasons(second));
    const double percent = (tests.result(second)[QStringLiteral("efficiency")].toDouble() /
                                tests.result(first)[QStringLiteral("efficiency")].toDouble() - 1) * 100;
    ASSERT_GT(percent, 2);
    EXPECT_EQ(QStringLiteral("Effizienz +%1 % gegenüber dem Test vom 1. November 2026.").arg(qRound(percent)).toStdString(),
              said(second, "comparison"));
    EXPECT_EQ(1, tests.result(second)[QStringLiteral("change")].toInt());
    EXPECT_EQ("Einzelne Tests schwanken mit Schlaf, Hitze und Tagesform. Einen Trend nennt die App ab 4 gewerteten "
              "Tests über mindestens 7 Tage, das war Nummer 2.",
              said(second, "trend"));
    const QVariantList others = tests.result(second)[QStringLiteral("others")].toList();
    ASSERT_EQ(1, others.size());
    EXPECT_EQ(first, others.first().toMap()[QStringLiteral("id")].toString());
    EXPECT_EQ(QString(), others.first().toMap()[QStringLiteral("difference")].toString());
    // Seen from the first one there is nothing before
    EXPECT_EQ(0, tests.result(first)[QStringLiteral("change")].toInt());
}

TEST_F(MobeatzStandardTestRunTest, AnotherLevelBeginsAnotherSeries) {
    EXPECT_EQ(0, tests.lastLevel(true));
    const QString first = wholeTest(12), second = wholeTest(10);
    EXPECT_EQ(10, tests.lastLevel(true));
    EXPECT_EQ(0, tests.lastLevel(false)) << "the simulator is somebody else";
    EXPECT_TRUE(tests.result(second)[QStringLiteral("others")].toList().isEmpty());
    EXPECT_EQ(first, tests.latest(12, true));
    EXPECT_EQ(QString(), tests.latest(11, true));
    EXPECT_EQ("Auf dieser Stufe gibt es noch keinen gewerteten Test. Damit beginnt eine neue Vergleichsreihe.",
              tests.outlook(11, true).toStdString());
    EXPECT_EQ("Wird mit deinem Test vom 1. November 2026 verglichen.", tests.outlook(12, true).toStdString());
}

TEST_F(MobeatzStandardTestRunTest, NeverComparesAnotherEvaluationSilently) {
    const QString first = wholeTest(12);
    trainer->evaluation.setMode(Evaluation::PowerHalved);
    tests.update(live, trainer, now);
    EXPECT_EQ("So wie jetzt beginnt eine neue Vergleichsreihe. Beim letzten Test auf dieser Stufe: Auswertung Automatik "
              "statt Watt halbiert.",
              tests.outlook(12, true).toStdString());
    const QString second = wholeTest(12);
    EXPECT_EQ("Der erste gewertete Test unter diesen Bedingungen. Ab dem nächsten steht hier der Vergleich.",
              said(second, "comparison"));
    EXPECT_EQ("Auswertung Automatik statt Watt halbiert", tests.result(second)[QStringLiteral("others")].toList().first()
              .toMap()[QStringLiteral("difference")].toString().toStdString());

    // A correction afterwards counts at once, for the values and for the comparison
    const double power = tests.result(first)[QStringLiteral("power")].toDouble();
    ASSERT_TRUE(store.correct(first, 0.5, 1));
    EXPECT_NEAR(power / 2, tests.result(first)[QStringLiteral("power")].toDouble(), 0.01);
}

TEST_F(MobeatzStandardTestRunTest, AnotherDriverBeginsAnotherSeries) {
    wholeTest(12);
    trainer->setProperty(TrainerDriver::chosenProperty, true);
    EXPECT_EQ("So wie jetzt beginnt eine neue Vergleichsreihe. Beim letzten Test auf dieser Stufe: anderer Trainer oder "
              "Treiber.",
              tests.outlook(12, true).toStdString());
    EXPECT_EQ("Der erste gewertete Test unter diesen Bedingungen. Ab dem nächsten steht hier der Vergleich.",
              said(wholeTest(12), "comparison"));
}

TEST_F(MobeatzStandardTestRunTest, SaysATrendFromFourTestsOn) {
    QString last;
    for (const double rpm : {60, 65, 70, 75})
        last = wholeTest(12, rpm);
    EXPECT_EQ(0u, said(last, "trend").find("Alle 4 gewerteten Tests: Effizienz +")) << said(last, "trend");
}

TEST_F(MobeatzStandardTestRunTest, KeepsAnAbortedTestWithTheReason) {
    choose(12);
    beginTraining();
    control.allow(ResistanceControl::Plan);
    train(701);
    plan.abort();
    train(900); // goes on without it
    const QString aborted = stop();
    EXPECT_EQ("Die Wertung endete nach 6:40 von 20:00 Minuten.", reasons(aborted));
    EXPECT_FALSE(tests.result(aborted)[QStringLiteral("counts")].toBool());
    EXPECT_EQ(QStringLiteral("test"), store.info(aborted).kind);

    choose(12);
    beginTraining();
    train(100);
    EXPECT_EQ("Der Test endete schon im Aufwärmen.", reasons(stop()));

    // Not counted, so not compared with
    const QString whole = wholeTest(12);
    EXPECT_EQ("Der erste gewertete Test unter diesen Bedingungen. Ab dem nächsten steht hier der Vergleich.",
              said(whole, "comparison"));
    EXPECT_EQ(2, tests.result(whole)[QStringLiteral("others")].toList().size());
}

TEST_F(MobeatzStandardTestRunTest, StoppingWhileCoolingDownIsFine) {
    choose(12);
    beginTraining();
    control.allow(ResistanceControl::Plan);
    train(1520);
    EXPECT_EQ("", reasons(stop()));
}

TEST_F(MobeatzStandardTestRunTest, NotesPausesAndAChangedLevel) {
    choose(12);
    beginTraining();
    control.allow(ResistanceControl::Plan);
    train(600);
    trainer->setPaused(true);
    train(100);
    trainer->setPaused(false);
    train(100);
    trainer->pressResistance(9);
    train(820);
    const std::string said = reasons(stop());
    EXPECT_NE(std::string::npos, said.find("Du hast während der Wertung 1:4")) << said;
    EXPECT_NE(std::string::npos, said.find("Minuten nicht auf Stufe 12.")) << said;
}

TEST_F(MobeatzStandardTestRunTest, RunsWithoutPermissionToo) {
    choose(12);
    beginTraining();
    train(310);
    trainer->pressResistance(12); // by hand
    train(1300);
    const QString id = stop();
    EXPECT_TRUE(sent.isEmpty());
    EXPECT_EQ("", reasons(id));
}

TEST_F(MobeatzStandardTestRunTest, TheNextTrainingIsNoTest) {
    wholeTest(12);
    program->clearRows();
    beginTraining();
    train(120);
    const QString id = stop();
    EXPECT_FALSE(tests.isTest(id));
    EXPECT_EQ(QString(), store.info(id).kind);
    EXPECT_TRUE(tests.result(id).isEmpty());

    // Also after a test that was never stored
    choose(12);
    beginTraining();
    train(20);
    program->clearRows();
    beginTraining();
    train(120);
    EXPECT_FALSE(tests.isTest(stop()));
}

TEST_F(MobeatzStandardTestRunTest, ALongerExportKeepsTheTestAndTheEntriesOfThePerson) {
    choose(12);
    beginTraining();
    control.allow(ResistanceControl::Plan);
    train(400);
    const QString id = store.finish(writeTraining(folder.filePath(QStringLiteral("export.fit")), lines));
    store.edit(id, {{QStringLiteral("kind"), QStringLiteral("locker")}});
    train(1200);
    EXPECT_EQ(id, stop());
    EXPECT_EQ("", reasons(id));
    EXPECT_EQ(QStringLiteral("locker"), store.info(id).kind);
}

TEST_F(MobeatzStandardTestRunTest, KnowsWhetherATrainingHasBegun) {
    EXPECT_FALSE(tests.trainingBegun());
    choose(12);
    beginTraining();
    train(5);
    EXPECT_TRUE(tests.trainingBegun());
    stop();
    EXPECT_FALSE(tests.trainingBegun());
}

TEST_F(MobeatzStandardTestRunTest, ThePulseControlStaysOffDuringTheTest) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
    PulseControl &pulse = *live.pulseControl();
    live.powerControl()->connectTo(&control);
    pulse.connectTo(&control, live.powerControl());
    pulse.setMaximumLevel(20);
    const auto tick = [&] {
        train(1);
        live.powerControl()->update(live, trainer, now);
        pulse.update(live, trainer, now);
    };
    load({{1, {section(60, PlanSection::Zone, 2)}}});
    beginTraining();
    for (int i = 0; i < 5; i++)
        tick();
    ASSERT_TRUE(pulse.start()) << qPrintable(pulse.refusal());

    choose(12); // in the running training, without the permission for the app
    tick();
    EXPECT_EQ(PulseControl::Off, pulse.state());
    EXPECT_EQ(ResistanceControl::Nobody, control.owner());
    EXPECT_EQ("Während des Standardtests bleibt „Puls halten“ aus.", pulse.refusal().toStdString());
    EXPECT_FALSE(pulse.start());

    plan.abort();
    tick();
    EXPECT_EQ("", pulse.refusal().toStdString());
}

/** Fortsetzen: another run of the app takes the test over from its note. */
class MobeatzStandardTestResumeTest : public MobeatzStandardTestRunTest {
  protected:
    StandardTests later;
    /** Trains so long, then goes on in the other run. */
    void trainAndResume(int before, int after) {
        choose(12);
        beginTraining();
        control.allow(ResistanceControl::Plan);
        train(before);
        const QString noted = tests.run().toString();
        QObject::disconnect(&store, nullptr, &tests, nullptr);
        later.setStore(&store);
        later.resume(noted, live);
        later.update(live, trainer, now);
        EXPECT_TRUE(later.trainingBegun());
        for (int i = 0; i < after; i++) {
            train(1);
            later.update(live, trainer, now);
        }
    }
};

TEST_F(MobeatzStandardTestResumeTest, CutOffWhileItCountedItIsStoredWithTheReason) {
    trainAndResume(700, 200);
    EXPECT_EQ(12, later.run().level);
    EXPECT_EQ(301, later.run().from);
    EXPECT_EQ(live.seconds(), later.run().to);
    EXPECT_TRUE(later.run().interrupted);
    const QString id = stop();
    ASSERT_TRUE(later.isTest(id));
    EXPECT_EQ("test", store.info(id).kind.toStdString());
    const QVariantMap result = later.result(id);
    EXPECT_FALSE(result["counts"].toBool());
    EXPECT_NE(-1, result["reasons"].toStringList().join('|').indexOf("Verbindung")) << result["reasons"].toStringList().join('|').toStdString();
}

TEST_F(MobeatzStandardTestResumeTest, CutOffWhileCoolingDownItCounts) {
    trainAndResume(1520, 60);
    EXPECT_FALSE(later.run().interrupted);
    const QString id = stop();
    ASSERT_TRUE(later.isTest(id));
    EXPECT_TRUE(later.result(id)["counts"].toBool()) << later.result(id)["reasons"].toStringList().join('|').toStdString();
}

TEST_F(MobeatzStandardTestResumeTest, ATrainingWithoutATestIsStillNone) {
    later.setStore(&store);
    later.resume(QStringLiteral("locker"), live);
    later.update(live, trainer, now);
    EXPECT_EQ(0, later.run().level);
}

// The plan ended while the connection was broken, and comes back when that becomes a pause
TEST_F(MobeatzStandardTestRunTest, AGapWhileCoolingDownThatBecomesAPauseKeepsTheTest) {
    choose(12);
    beginTraining();
    control.allow(ResistanceControl::Plan);
    train(1520);
    const StandardTest::Run before = tests.run();
    ASSERT_TRUE(before.complete());
    const int second = live.seconds();
    for (int i = 0; i < 300; i++) { // a device that is not connected
        program->enabled = false;
        program->scheduler();
        program->enabled = true;
        program->scheduler();
        trainer->advance(1);
        live.update(trainer);
        live.update(nullptr);
        tests.update(live, nullptr, now += 1000);
    }
    ASSERT_TRUE(plan.finished());
    trainer->setPaused(true);
    live.goBackTo(QTime(0, 0).secsTo(trainer->elapsedTime()) - 300);
    ASSERT_EQ(second, live.seconds());
    ASSERT_TRUE(plan.started());
    tests.update(live, trainer, now += 1000);
    EXPECT_EQ(before.toString().toStdString(), tests.run().toString().toStdString());
    EXPECT_EQ("", reasons(stop()));
}

// The connection breaks: the driver counts from 0 when it is back
TEST(MobeatzStandardTestConnectionTest, ABrokenConnectionIsNoted) {
    TestSettings settings(QStringLiteral("QZTests"), QStringLiteral("MobeatzStandardTestConnection"));
    settings.activate();
    StandardTests tests;
    LiveState live;
    QScopedPointer<trainprogram> program;
    ResistanceControl control;
    bluetooth manager(false, QString(), true, true, 200, true, false, 4, 1.0, false);
    live.plan()->connectTo(&control, [&](const QList<trainrow> &rows, const QString &) {
        program.reset(new trainprogram(rows, &manager));
        return program.data();
    });
    ASSERT_TRUE(live.plan()->load(StandardTest::plan(12)));
    fakeelliptical trainer(false, false, true), again(false, false, true);
    qint64 now = 0;
    const auto train = [&](fakeelliptical *device, int seconds) {
        for (int i = 0; i < seconds; i++) {
            if (device)
                device->advance(1);
            program->enabled = true;
            program->scheduler();
            live.update(device);
            tests.update(live, device, now += 1000);
        }
    };
    train(&trainer, 20);
    EXPECT_EQ(12, tests.run().level);
    EXPECT_FALSE(tests.run().interrupted);
    train(nullptr, 5);
    train(&again, 5);
    EXPECT_EQ(12, tests.run().level);
    EXPECT_TRUE(tests.run().interrupted);
}

} // namespace
