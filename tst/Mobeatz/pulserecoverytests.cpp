#include "Tools/testsettings.h"
#include "appfunctions.h"
#include "heartzones.h"
#include "pulserecovery.h"
#include "statictrainer.h"
#include "trainingfiles.h"

#include <QSignalSpy>
#include <cmath>
#include <gtest/gtest.h>

namespace {

/** The pulse of the first minute after a training. The clock is the one of the test. */
class MobeatzPulseRecoveryTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPulseRecovery")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    PulseRecovery recovery;
    StaticTrainer trainer{100, qQNaN(), 60, 6};
    qint64 now = 1000000;
    const QDateTime evening{QDate(2026, 12, 20), QTime(18, 0)};

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.setValue(HeartZones::maximumKey, 180); // zone 2 from 108
        settings.qsettings.sync();
        settings.activate();
        store = std::make_unique<TrainingStore>(folder.path());
        recovery.setStore(store.get());
    }
    /** So many seconds with a new value in each, 0 without one. As MobeatzApp it looks five times a second. */
    void pass(int seconds, const std::function<double(int)> &pulse, int ant = 0) {
        for (int i = 0; i < seconds; i++) {
            if (pulse(i) > 0)
                trainer.setHeart(pulse(i));
            for (int part = 0; part < 5; part++)
                recovery.update(&trainer, ant, now += 200);
        }
    }
    void pass(int seconds, double pulse) {
        pass(seconds, [=](int) { return pulse; });
    }
    /** From this pulse down to the other one within the minute. */
    static std::function<double(int)> falling(double from, double to) {
        return [=](int second) { return std::round(from + (to - from) * qMin(1.0, second / 50.0)) + second % 2 * 2 - 1; };
    }
    QString finish(int day = 0) { return storeTraining(*store, evening.addDays(day)); }
    double stored(const QString &id) { return store->info(id).heartRecovery; }
};

} // namespace

TEST_F(MobeatzPulseRecoveryTest, IsThePulseAtTheEndMinusThatAfterAMinute) {
    pass(10, 150);
    const QString id = finish();
    EXPECT_EQ("measuring", recovery.state().toStdString());
    EXPECT_EQ(id, recovery.trainingId());
    EXPECT_EQ(60, recovery.secondsLeft());
    EXPECT_EQ(150, recovery.before());
    EXPECT_TRUE(std::isnan(stored(id)));
    pass(59, falling(150, 118));
    EXPECT_EQ("measuring", recovery.state().toStdString());
    EXPECT_EQ(1, recovery.secondsLeft());
    pass(1, 118);
    EXPECT_EQ("measured", recovery.state().toStdString());
    EXPECT_EQ(118, recovery.after());
    EXPECT_EQ(32, recovery.drop());
    EXPECT_EQ(32, stored(id));
}

TEST_F(MobeatzPulseRecoveryTest, OneWrongValueDecidesNothing) {
    pass(9, 150);
    pass(1, 170);
    finish();
    EXPECT_EQ(154, recovery.before()); // the mean of five seconds
    pass(59, falling(150, 118));
    pass(1, 98);
    EXPECT_NEAR(114, recovery.after(), 1);
}

TEST_F(MobeatzPulseRecoveryTest, IsOfferedOnlyWithAFreshPulseInZone2) {
    finish(); // never a pulse
    EXPECT_EQ("", recovery.state().toStdString());
    pass(10, 107);
    finish(1);
    EXPECT_EQ("", recovery.state().toStdString());
    pass(10, 108);
    finish(2);
    EXPECT_EQ("measuring", recovery.state().toStdString());
    recovery.cancel();
    pass(10, 150);
    pass(6, 0.0); // the trainer has sent the last one six seconds ago
    finish(3);
    EXPECT_EQ("", recovery.state().toStdString());
}

TEST_F(MobeatzPulseRecoveryTest, HasNoValueWithoutAPulseAtTheEnd) {
    pass(10, 150);
    const QString id = finish();
    pass(40, falling(150, 118));
    EXPECT_GT(recovery.pulse(), 0);
    pass(12, 0.0);
    EXPECT_EQ("measuring", recovery.state().toStdString()); // it may come back
    EXPECT_EQ(0, recovery.pulse());
    pass(8, 0.0);
    EXPECT_EQ("failed", recovery.state().toStdString());
    pass(5, 118);
    EXPECT_EQ("failed", recovery.state().toStdString());
    EXPECT_TRUE(std::isnan(stored(id)));
}

TEST_F(MobeatzPulseRecoveryTest, OutlastsAGapBeforeTheEnd) {
    pass(10, 150);
    finish();
    pass(20, falling(150, 118));
    pass(20, 0.0);
    pass(20, falling(120, 118));
    EXPECT_EQ("measured", recovery.state().toStdString());
}

TEST_F(MobeatzPulseRecoveryTest, TakesNoPulseThatStandsStill) {
    pass(10, 150);
    const QString id = finish();
    pass(30, falling(150, 130));
    pass(30, 130); // sent again and again
    EXPECT_EQ("failed", recovery.state().toStdString());
    EXPECT_TRUE(std::isnan(stored(id)));
}

TEST_F(MobeatzPulseRecoveryTest, SaysHonestlyThatThePulseHasNotFallen) {
    pass(10, 120);
    const QString id = finish();
    pass(60, falling(120, 131));
    EXPECT_EQ("measured", recovery.state().toStdString());
    EXPECT_EQ(0, recovery.drop());
    EXPECT_GT(recovery.after(), recovery.before());
    EXPECT_EQ(0, stored(id)); // which is not the same as not measured
}

TEST_F(MobeatzPulseRecoveryTest, GoesByTheClockAndNotByTheNumberOfLooks) {
    pass(10, 150);
    const QString id = finish();
    pass(20, falling(150, 118));
    now += 90000; // the phone was asleep
    pass(1, 100);
    EXPECT_EQ("failed", recovery.state().toStdString());
    EXPECT_TRUE(std::isnan(stored(id)));
}

TEST_F(MobeatzPulseRecoveryTest, CanBeSkipped) {
    pass(10, 150);
    const QString id = finish();
    pass(20, falling(150, 118));
    recovery.cancel();
    EXPECT_EQ("", recovery.state().toStdString());
    pass(60, falling(130, 118));
    EXPECT_EQ("", recovery.state().toStdString());
    EXPECT_TRUE(std::isnan(stored(id)));
}

TEST_F(MobeatzPulseRecoveryTest, GoesOnWithoutTheTrainer) {
    pass(10, 150);
    const QString id = finish();
    trainer.online = false; // the belt reports to the same object
    pass(60, falling(150, 118));
    EXPECT_EQ(32, stored(id));

    // ANT+ comes with the packets of the trainer, without them directly
    pass(10, 150);
    const QString other = finish(1);
    for (int i = 0; i < 300; i++)
        recovery.update(&trainer, 125 - i / 50, now += 200);
    EXPECT_EQ("measured", recovery.state().toStdString());
    EXPECT_NEAR(30, stored(other), 1);
}

TEST_F(MobeatzPulseRecoveryTest, NamesTheMeasurementBefore) {
    const auto measure = [&](int day, double after) {
        pass(10, 150);
        const QString id = finish(day);
        pass(60, falling(150, after));
        return id;
    };
    measure(0, 130);
    EXPECT_TRUE(recovery.earlier().isEmpty());
    store->exclude(measure(1, 110), true);
    store->set(measure(2, 105), {{"simulated", 1}});
    finish(3);
    recovery.cancel(); // not measured
    measure(4, 120);
    EXPECT_EQ(20, recovery.earlier()["value"].toInt());
    EXPECT_EQ(evening, recovery.earlier()["date"].toDateTime());
}

TEST_F(MobeatzPulseRecoveryTest, NeedsTheHistory) {
    AppFunctions functions;
    functions.select({"elliptical"});
    pass(10, 150);
    finish();
    EXPECT_EQ("", recovery.state().toStdString());
}

TEST_F(MobeatzPulseRecoveryTest, StaysWithTheTrainingWhateverChangesIt) {
    const QList<SessionLine> lines = trainingLines(evening, 600);
    pass(10, 150);
    const QString id = store->finish(writeTraining(folder.filePath("a.fit"), lines.mid(0, 500)));
    pass(60, falling(150, 118));
    ASSERT_EQ(32, stored(id));
    QSignalSpy extended(store.get(), &TrainingStore::extended);
    store->finish(writeTraining(folder.filePath("b.fit"), lines));
    EXPECT_EQ(1, extended.size());
    EXPECT_TRUE(store->correct(id, 0.5, 1));
    EXPECT_TRUE(store->edit(id, {{"note", "gut"}}));
    EXPECT_EQ(32, stored(id));
    EXPECT_EQ(32, store->details(id)["heartRecovery"].toDouble());
}

TEST_F(MobeatzPulseRecoveryTest, CanBeTriedWithTheSimulator) {
    fakeelliptical simulated(false, false, true);
    simulated.advance(410); // in the first interval
    LiveState live;
    live.update(&simulated);
    const auto second = [&] {
        simulated.advance(1);
        live.update(&simulated);
        recovery.update(&simulated, 0, now += 1000);
    };
    for (int i = 0; i < 10; i++)
        second();
    finish();
    ASSERT_EQ("measuring", recovery.state().toStdString());
    simulated.setPaused(true);
    live.update(&simulated);
    const int seconds = live.seconds();
    const double power = live.averageEfficiency();
    for (int i = 0; i < 60; i++)
        second();
    EXPECT_EQ("measured", recovery.state().toStdString());
    // As a person, not at once to the pulse of somebody who rests
    EXPECT_GE(recovery.drop(), 20);
    EXPECT_LE(recovery.drop(), 45);
    EXPECT_EQ(seconds, live.seconds()); // no second is added to the training
    EXPECT_EQ(power, live.averageEfficiency());
}
