#include "body.h"
#include "pulsemodel.h"
#include "training.h"

#include <gtest/gtest.h>

namespace {

constexpr Body usual{"usual", 320, 20, 10, 25, 40, 0};
constexpr Body byTheLegs{"pulse by the legs", 380, 50, 10, 25, 40, 0};

/** Four minutes each at these W and rpm. */
Training ride(const Body &body, const QVector<QPair<double, double>> &parts) {
    Training training;
    Heart heart(body);
    for (const auto &[power, cadence] : parts) {
        for (int second = 0; second < 240; second++) {
            training.power.append(power);
            training.cadence.append(cadence);
            training.heart.append(qRound(heart.second(power, cadence)));
        }
    }
    training.info.seconds = training.power.size();
    return training;
}
const QVector<QPair<double, double>> music{{90, 88}, {150, 88}, {110, 128}, {170, 100}, {100, 145}, {130, 85}, {180, 115}, {120, 138}};

PulseModel learned(const Body &body, int trainings = 1) {
    PulseModel model;
    for (int i = 0; i < trainings; i++) {
        model.begin();
        model.learn(ride(body, music));
    }
    return model;
}

TEST(MobeatzPulseModelTest, KnowsWhereThePulseSettles) {
    for (const Body &body : {usual, byTheLegs}) {
        const PulseModel model = learned(body);
        for (const auto &[power, cadence] : QVector<QPair<double, double>>{{100, 90}, {160, 90}, {100, 140}, {140, 115}})
            EXPECT_NEAR(body.settled(power, cadence), model.predicted(power, cadence, 16), 5) << body.name << power << " W, " << cadence << " rpm";
        EXPECT_TRUE(model.sure());
        EXPECT_LE(model.error(), 6);
        EXPECT_NEAR(8 * 24 - 12, model.values(), 1);
    }
}

TEST(MobeatzPulseModelTest, SaysHowManyWattsMoreThePulseNeeds) {
    PulseModel model = learned(usual);
    model.begin();
    model.learn(ride(usual, {{90, 100}, {90, 100}}));
    const double needed = model.powerFor(145, 100, true);
    EXPECT_NEAR(145, usual.settled(needed, 100), 5);
    EXPECT_NEAR(usual.settled(90, 100), model.settles(90, 100), 2) << "it is there already";
}

TEST(MobeatzPulseModelTest, ThePulseOnItsWayIsNotTheOneThatComes) {
    PulseModel model = learned(usual);
    model.begin();
    Training training = ride(usual, {{90, 100}, {150, 100}});
    training.power.resize(240 + 25);
    model.learn(training);
    EXPECT_LT(training.heart.at(264), usual.settled(150, 100) - 5);
    EXPECT_NEAR(usual.settled(150, 100), model.settles(150, 100), 6);
}

TEST(MobeatzPulseModelTest, SaysHowThePulseGetsThereAndHowFarOffThatMayBe) {
    PulseModel model = learned(usual);
    model.begin();
    model.learn(ride(usual, {{90, 100}}));
    const double now = usual.settled(90, 100), then = usual.settled(150, 100);
    EXPECT_NEAR(now, model.ahead(150, 100, 0).pulse, 1.5);
    EXPECT_NEAR((now + then) / 2, model.ahead(150, 100, 35).pulse, 6) << "on its way";
    EXPECT_NEAR(then, model.ahead(150, 100, 180).pulse, 6);
    EXPECT_NEAR(now, model.ahead(90, 100, 180).pulse, 2.5);
    EXPECT_GT(model.ahead(150, 100, 180).off, model.ahead(90, 100, 180).off) << "a change can be another one";
    EXPECT_GT(model.ahead(90, 100, 180).off, model.ahead(90, 100, 20).off);
    EXPECT_GT(model.ahead(150, 100, 180, 20).off, model.ahead(150, 100, 180).off + 1) << "who knows the power";
}

TEST(MobeatzPulseModelTest, SaysNothingWithTooFewValuesOrRightAfterTheStart) {
    PulseModel model;
    model.begin();
    model.learn(ride(usual, {{90, 100}}));
    EXPECT_TRUE(qIsNaN(model.ahead(90, 100, 60).pulse));
    model = learned(usual);
    model.begin();
    for (int i = 0; i < 200; i++) {
        model.measured(90, 100, 110);
        EXPECT_EQ(i >= 120, qIsFinite(model.ahead(90, 100, 60).off)) << i;
    }
    for (int i = 0; i < 2; i++) // a trainer that skips a value is no pause
        model.measured(qQNaN(), qQNaN(), 110);
    EXPECT_TRUE(qIsFinite(model.ahead(90, 100, 60).off));
    for (int i = 0; i < 10; i++)
        model.measured(0, 0, 105);
    model.measured(90, 100, 104);
    EXPECT_TRUE(qIsNaN(model.ahead(90, 100, 60).off)) << "a real one is";
}

TEST(MobeatzPulseModelTest, AFasterCadenceNeedsFewerWatts) {
    const PulseModel model = learned(byTheLegs);
    const double really = byTheLegs.powerFor(140, 90) - byTheLegs.powerFor(140, 135);
    EXPECT_NEAR(really, model.powerOfCadence(45, false), 25);
    EXPECT_LT(model.powerOfCadence(45, true), model.powerOfCadence(45, false));
}

TEST(MobeatzPulseModelTest, WithoutValuesItIsCarefulAndSaysSo) {
    PulseModel model;
    EXPECT_FALSE(model.sure());
    EXPECT_TRUE(qIsNaN(model.error()));
    EXPECT_EQ(0, model.values());
    model.begin();
    model.learn(ride(usual, {{90, 100}}));
    EXPECT_FALSE(model.sure());
    const double needed = model.powerFor(145, 100, true);
    EXPECT_GT(needed, 110);
    EXPECT_LT(needed, usual.powerFor(145, 100) + 10);
}

TEST(MobeatzPulseModelTest, FindsOutHowLateThePulseFollows) {
    Body slow = usual, quick = usual;
    slow.dead = 20, slow.up = 60, slow.down = 80;
    quick.dead = 3, quick.up = 12, quick.down = 16;
    const PulseModel ofSlow = learned(slow), ofQuick = learned(quick);
    EXPECT_GE(ofSlow.delay(), 60);
    EXPECT_LE(ofQuick.delay(), 25);
    for (const PulseModel &model : {ofSlow, ofQuick})
        EXPECT_NEAR(usual.settled(160, 95) - usual.settled(100, 95), model.predicted(160, 95, 5) - model.predicted(100, 95, 5), 5);
}

TEST(MobeatzPulseModelTest, NonsenseDoesNotBendItOutOfShape) {
    PulseModel model = learned(usual);
    Training training = ride(usual, music);
    for (int i = 0; i < training.heart.size(); i++)
        training.heart[i] = 260 - training.power.at(i); // falls with the power
    for (int i = 0; i < 5; i++) {
        model.begin();
        model.learn(training);
    }
    EXPECT_GT(model.predicted(200, 100, 0), model.predicted(100, 100, 0) + 10);
    EXPECT_GE(model.predicted(100, 140, 0), model.predicted(100, 90, 0));
    EXPECT_GE(model.powerOfCadence(30, true), 0);
}

TEST(MobeatzPulseModelTest, MissingValuesTeachNothing) {
    PulseModel model;
    model.begin();
    for (int i = 0; i < 600; i++)
        model.measured(120, 100, qQNaN());
    for (int i = 0; i < 600; i++)
        model.measured(0, 0, 120);
    for (int i = 0; i < 600; i++)
        model.measured(qQNaN(), qQNaN(), 120);
    EXPECT_EQ(0, model.values());
    EXPECT_TRUE(qIsFinite(model.settles(100, 100)));
}

TEST(MobeatzPulseModelTest, AnotherDayIsNoReasonToForget) {
    PulseModel model = learned(usual, 3);
    Body tired = usual;
    tired.capacity = 290;
    Training training = ride(tired, {{100, 100}, {100, 100}});
    model.begin();
    model.learn(training);
    EXPECT_NEAR(tired.settled(100, 100), model.settles(100, 100), 3);
    EXPECT_NEAR(tired.settled(150, 100), model.settles(150, 100), 7);
}

} // namespace
