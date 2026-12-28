#include "Tools/testsettings.h"
#include "body.h"
#include "livestate.h"
#include "progress.h"
#include "pulselearner.h"
#include "trainingfiles.h"

#include <QTest>
#include <memory>

namespace {

class MobeatzPulseLearnerTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPulseLearner")};
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    LiveState live;
    PulseControl &control = *live.pulseControl();
    PulseLearner learner{control};
    const QDateTime begin{QDate(2026, 5, 4), QTime(18, 0)};
    const Body body{"usual", 320, 20, 10, 25, 40, 0};

    void SetUp() override {
        settings.qsettings.clear();
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
        settings.qsettings.sync();
        settings.activate();
        store = std::make_unique<TrainingStore>(folder.path());
    }
    /** Half an hour with changing W and rpm. */
    QString train(int day) {
        Heart heart(body);
        return storeTraining(*store, begin.addDays(day), 1800, [&](int second) {
            const double power = 90 + 20 * (second / 240 % 4), cadence = second / 480 % 2 ? 120 : 90;
            return TrainingSecond{power, std::round(heart.second(power, cadence)), cadence, 6};
        });
    }
    bool waitFor(int values) {
        return QTest::qWaitFor([&] { return qAbs(control.model().values() - values) <= 2; }, 20000);
    }
};

TEST_F(MobeatzPulseLearnerTest, KnowsThePersonFromHerStoredTrainings) {
    train(0);
    train(1);
    EXPECT_EQ("Lernt noch: noch keine Werte aus deinen Trainings", control.knowledge());
    learner.setStore(store.get());
    ASSERT_TRUE(waitFor(336)) << control.model().values(); // 28 minutes of each, without the first two
    EXPECT_NEAR(body.settled(140, 90) - body.settled(90, 90), control.model().predicted(140, 90, 9) - control.model().predicted(90, 90, 9), 4);
    EXPECT_TRUE(control.knowledge().startsWith(QStringLiteral("Kennt deinen Puls: "))) << qPrintable(control.knowledge());
    EXPECT_TRUE(control.knowledge().contains(QStringLiteral(" Werte aus Watt, Tritt und Puls, erwarteter Fehler ± "))) << qPrintable(control.knowledge());
}

TEST_F(MobeatzPulseLearnerTest, FollowsTheStore) {
    learner.setStore(store.get());
    const QString first = train(0);
    ASSERT_TRUE(waitFor(168));
    train(1);
    ASSERT_TRUE(waitFor(336));
    ASSERT_TRUE(store->exclude(first, true));
    ASSERT_TRUE(waitFor(168));
    ASSERT_TRUE(store->remove(store->all().constFirst().id, false));
    ASSERT_TRUE(waitFor(0));
}

TEST_F(MobeatzPulseLearnerTest, LeavesOutWhatIsNotOfThisPersonOnACrosstrainer) {
    ASSERT_TRUE(store->edit(train(0), {{"device", "cycling"}}));
    train(1);
    fakeSimulatedTraining(*store, begin.addDays(2)); // last: what follows in this store would count as simulated too
    learner.setStore(store.get());
    ASSERT_TRUE(waitFor(168)) << control.model().values();
    QTest::qWait(300);
    EXPECT_NEAR(168, control.model().values(), 2);
}

TEST_F(MobeatzPulseLearnerTest, ReadsNothingWhileTheFunctionIsOff) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), false);
    settings.qsettings.sync();
    train(0);
    learner.setStore(store.get());
    QTest::qWait(500);
    EXPECT_EQ(0, control.model().values());
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/pulseControl"), true);
    settings.qsettings.sync();
    learner.update();
    EXPECT_TRUE(waitFor(168));
}

} // namespace
