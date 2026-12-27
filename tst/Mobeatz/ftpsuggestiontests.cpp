#include "Tools/testsettings.h"
#include "bodydata.h"
#include "ftpsuggestion.h"
#include "simulatedbike.h"
#include "statictrainer.h"
#include "trainingfiles.h"

#include <QTest>

namespace {

struct RealBike : StaticTrainer {
    RealBike() : StaticTrainer(200, 140, 90, 30) {}
    BLUETOOTH_TYPE deviceType() override { return BIKE; }
};

class MobeatzFtpSuggestionTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzFtpSuggestion")};
    QTemporaryDir folder;
    TrainingStore store{folder.path()};
    BodyData body;
    FtpSuggestion suggestion{&body};
    const QDateTime today = QDateTime::currentDateTime().addSecs(-3 * 3600);

    MobeatzFtpSuggestionTest() {
        settings.qsettings.clear();
        settings.activate();
        EXPECT_EQ(QString(), body.saveFtp("200"));
        suggestion.setStore(&store);
    }
    struct Ride {
        int daysAgo = 1;
        BLUETOOTH_TYPE type = BIKE;
        bool recorded = true; // false: nothing came from a real trainer
        bool simulated = false;
        int pauseAt = 0;
        int seconds = 1800;
        std::function<double(int)> power;
    };
    /** Half an hour, 20 minutes of it with this power. */
    QString add(double power, Ride ride) {
        if (!ride.power)
            ride.power = [power](int second) { return second >= 300 && second < 1500 ? power : 100.0; };
        // The store hears of the training while it runs. Each has a recording of its own
        const QString recording = ride.recorded ? QStringLiteral("%1.qzraw").arg(store.all().size()) : QString();
        LiveState live;
        RealBike real;
        SimulatedBike simulator;
        const auto track = [&](bool paused, qint64 now) {
            bluetoothdevice &bike = ride.simulated ? static_cast<bluetoothdevice &>(simulator) : real;
            bike.setPaused(paused);
            live.update(&bike);
            store.track(live, recording, {}, QString(), now);
        };
        real.setMotion(30, 90);
        track(false, 1000);
        real.setSeconds(1);
        simulator.setPerson(90, 38);
        simulator.setPaused(false);
        simulator.advance(20);
        track(false, 2000);
        if (ride.pauseAt > 0) {
            real.setSeconds(ride.pauseAt);
            track(false, 3000);
            track(true, 4000);
            track(false, 64000);
        }
        QTemporaryDir exported;
        const QString file = exported.filePath(QStringLiteral("export.fit"));
        qfit::save(file, trainingLines(today.addDays(-ride.daysAgo), ride.seconds, [&](int second) {
            return TrainingSecond{ride.power(second), 140, 90, 30};
        }), ride.type);
        const QString id = store.finish(file);
        EXPECT_FALSE(id.isEmpty());
        figure();
        return id;
    }
    /** As the page after a training has it done. */
    void figure() {
        store.comparison()->setNeeded(true);
        EXPECT_TRUE(QTest::qWaitFor([this] { return !store.comparison()->running(); }, 20000));
        QTest::qWait(20);
        store.comparison()->setNeeded(false);
    }
};

TEST_F(MobeatzFtpSuggestionTest, Suggests95PercentOfTheBest20MinutesAndWaitsForAYes) {
    EXPECT_EQ(0, suggestion.watts());
    add(230, {5});
    add(260, {2});
    EXPECT_EQ(247, suggestion.watts());
    EXPECT_EQ(260, suggestion.best());
    EXPECT_EQ(200, suggestion.current());
    EXPECT_EQ(today.addDays(-2).date(), suggestion.date().date());
    EXPECT_EQ("200", body.ftp());
    suggestion.accept();
    EXPECT_EQ("247", body.ftp());
    EXPECT_EQ(0, suggestion.watts());
}

TEST_F(MobeatzFtpSuggestionTest, SuggestsNothingThatIsNotHigher) {
    add(210, {2}); // 95 % are 199.5, as whole watts 200
    EXPECT_EQ(0, suggestion.watts());
    add(212, {});
    EXPECT_EQ(201, suggestion.watts());
}

TEST_F(MobeatzFtpSuggestionTest, NeedsAnFtpToCompareWith) {
    body.saveFtp("");
    add(260, {});
    EXPECT_EQ(0, suggestion.watts());
    body.saveFtp("200");
    EXPECT_EQ(247, suggestion.watts());
}

TEST_F(MobeatzFtpSuggestionTest, ANoCountsUntilThereIsMore) {
    add(260, {3});
    suggestion.decline();
    EXPECT_EQ(0, suggestion.watts());
    EXPECT_EQ("200", body.ftp());
    add(255, {2});
    EXPECT_EQ(0, suggestion.watts());
    add(270, {1});
    EXPECT_EQ(257, suggestion.watts()); // 256.5
}

TEST_F(MobeatzFtpSuggestionTest, CountsOnlyWhatARealBikeHasRecorded) {
    const QString simulated = add(400, {1, BIKE, true, true});
    ASSERT_TRUE(store.info(simulated).simulated);
    add(400, {2, ELLIPTICAL});
    add(400, {3, BIKE, false}); // the simulated devices of QZ, imported files
    EXPECT_EQ(0, suggestion.watts());
    const QString id = add(300, {4});
    EXPECT_EQ(285, suggestion.watts());
    store.exclude(id, true);
    EXPECT_EQ(0, suggestion.watts());
    store.exclude(id, false);
    EXPECT_EQ(285, suggestion.watts());
    store.correct(id, 0.8, 1);
    EXPECT_EQ(228, suggestion.watts());
    store.remove(id, false);
    EXPECT_EQ(0, suggestion.watts());
}

TEST_F(MobeatzFtpSuggestionTest, OldTrainingsSayNothingAboutNow) {
    add(300, {FtpSuggestion::days + 1});
    EXPECT_EQ(0, suggestion.watts());
    add(300, {FtpSuggestion::days - 1});
    EXPECT_EQ(285, suggestion.watts());
}

TEST_F(MobeatzFtpSuggestionTest, The20MinutesAreInOneGo) {
    Ride ride;
    ride.seconds = 2700;
    ride.pauseAt = 900;
    const QString id = add(300, ride); // the pause is within the 20 minutes
    ASSERT_EQ(1, store.info(id).pauses.size());
    ASSERT_EQ(900, store.info(id).pauses.constFirst().second);
    EXPECT_EQ(0, suggestion.watts()) << "10 minutes with 300 W and 10 with 100 W";
    ride.daysAgo = 2;
    ride.pauseAt = 300;
    add(300, ride);
    EXPECT_EQ(285, suggestion.watts());
}

} // namespace
