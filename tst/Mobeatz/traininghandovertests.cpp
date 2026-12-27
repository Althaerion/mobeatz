#include "Tools/testsettings.h"
#include "founddevices.h"
#include "statictrainer.h"
#include "traininghandover.h"

#include <gtest/gtest.h>

namespace {
/** A driver that takes over the counts of the trainer, as those of some bikes do. */
class CountingTrainer : public StaticTrainer {
  public:
    CountingTrainer() : StaticTrainer(100, 120, 60, 8) {}
    void count(double distance, double energy) {
        Distance = distance;
        KCal = energy;
    }
    void add(double distance) { Distance += distance; }
};
} // namespace

class MobeatzHandoverTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzHandover")};
    MobeatzHandoverTest() { activateForDevices(settings); }
};

TEST_F(MobeatzHandoverTest, ACountOfTheTrainerItselfDoesNotJump) {
    CountingTrainer before, after;
    before.count(3, 100);
    TrainingHandover(before).giveTo(after);
    EXPECT_DOUBLE_EQ(3, after.odometer());
    after.count(12.5, 700); // since it was switched on, perhaps with others
    EXPECT_DOUBLE_EQ(3, after.odometer());
    EXPECT_DOUBLE_EQ(100, after.calories().value());
    after.count(12.6, 703);
    EXPECT_NEAR(3.1, after.odometer(), 1e-9);
    EXPECT_NEAR(103, after.calories().value(), 1e-9);
}

TEST_F(MobeatzHandoverTest, ADriverThatAddsGoesOnAsWell) {
    CountingTrainer before, after;
    before.count(3, 100);
    TrainingHandover(before).giveTo(after);
    after.add(0.4); // for the time since it had its last packet, or since it exists
    EXPECT_NEAR(3, after.odometer(), 1e-9);
    after.add(0.1);
    EXPECT_NEAR(3.1, after.odometer(), 1e-9);
    after.clearStats(); // a new training
    after.add(0.2);
    EXPECT_NEAR(0.2, after.odometer(), 1e-9);
}

TEST_F(MobeatzHandoverTest, MeansMaximaAndModesGoOn) {
    StaticTrainer before(200, 150, 80, 8), after(100, 100, 60, 8);
    before.setSeconds(300);
    before.evaluation.setMode(Evaluation::CadenceHalved);
    before.setSeconds(600);
    TrainingHandover(before).giveTo(after);
    EXPECT_EQ(200, after.wattsMetric().max());
    EXPECT_EQ(150, after.currentHeart().max());
    EXPECT_EQ(80, after.currentCadence().average());
    EXPECT_EQ(0, after.wattsMetric().value()); // nothing was sent yet
    const QVector<Evaluation::Change> modes = after.evaluation.changes();
    ASSERT_EQ(3, modes.size());
    EXPECT_EQ(Evaluation::Automatic, modes.at(0).mode);
    EXPECT_EQ(300, modes.at(1).second);
    EXPECT_EQ(600, modes.at(2).second);
    EXPECT_EQ(Evaluation::Automatic, modes.at(2).mode);
}
