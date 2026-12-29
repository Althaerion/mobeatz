#include "body.h"
#include "pulseforecast.h"
#include "studioperson.h"

#include <QBluetoothDeviceInfo>
#include <QPointF>
#include <QSignalSpy>

#include <iostream>
#include <map>

namespace {

const Body bodies[] = {
    {"usual", 320, 20, 10, 25, 40, 8},     {"quick pulse", 320, 20, 3, 12, 18, 8}, {"slow pulse", 320, 20, 20, 70, 100, 8},
    {"pulse by the legs", 380, 50, 10, 25, 40, 8}, {"strong answer", 220, 15, 10, 25, 40, 8}, {"weak answer", 480, 25, 10, 25, 40, 8},
    {"tires", 320, 20, 10, 25, 40, 22},
};

class MobeatzPulseForecastTest : public PulseTraining {
  protected:
    PulseForecast forecast;
    int number = 60000;

    void newTrainer(bool guided) {
        trainer.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothUuid(), QStringLiteral("TEST%1").arg(++number), 0);
        trainer.takesLevels = !guided;
        trainer.seconds = 0; // another training, a day has only 86400
        trainer.sends = PulseTrainer::None;
        control.setMaximumLevel(25);
        settings.qsettings.setValue(HeartZones::maximumKey, 185);
    }
    static double powerOf(double cadence, double level) { return cadence * (0.3 + 0.12 * level); }
    /** A second with a person whose pulse answers. */
    double second(Heart &heart, Person &person, double cadence) {
        const double watts = powerOf(cadence, trainer.currentResistance().value()), pulse = heart.second(watts, cadence);
        trainer.second();
        trainer.setCadence(cadence);
        trainer.setWatts(watts * (1 + 0.04 * person.noise()));
        trainer.setHeart(qRound(pulse + 0.8 * std::sin(trainer.clock / 7.0) + person.noise()));
        now += 1000;
        tick();
        forecast.update(live, control, power, resistance, now);
        return pulse;
    }
    /** Rides by hand for so long, on changing levels and with changing songs. */
    void learn(const Body &body, int seconds) {
        Person person(trainer, {"", 300, 3, true, 0});
        Heart heart(body);
        const int levels[] = {5, 9, 7, 11, 6, 8, 12, 4};
        for (int i = 0; i < seconds; i++) {
            trainer.press(levels[i / 240 % 8]);
            second(heart, person, person.cadence(i));
        }
    }
    /** A training after one of half an hour, with a pulse of about 120 for 6 minutes. */
    void knownAt120(bool guided) {
        newTrainer(guided);
        learn(bodies[0], 1920);
        control.setLearned(PulseModel(control.model()));
        control.trainingStarted();
        now += 60000;
        control.setTarget(145);
        trainer.press(7);
        Person person(trainer, {"", 300, 3, true, 0});
        steady = QSharedPointer<Heart>::create(bodies[0]);
        for (int i = 0; i < 360; i++)
            second(*steady, person, 100);
        ASSERT_TRUE(control.model().sure());
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
    }
    void goOn(int seconds, double cadence = 100) {
        Person person(trainer, {"", 300, 3, true, 0});
        for (int i = 0; i < seconds; i++)
            second(*steady, person, cadence);
    }
    QSharedPointer<Heart> steady;
    static double endOf(const QVariantList &way) { return way.isEmpty() ? qQNaN() : way.constLast().toPointF().y(); }
};

// The width is honest: with an even cadence the pulse is really there in about 4 of 5 cases, for a person whose body
// follows another formula than the model. Counted apart for "kennt deinen Puls" and "lernt noch"
TEST_F(MobeatzPulseForecastTest, ThePulseComesWhereItWasSaidInFourOfFiveCases) {
    struct Said {
        int due, level;
        double pulse, off;
        bool sure;
        int ahead;
        double change;
    };
    std::map<std::pair<bool, int>, std::pair<int, int>> inside; // of all: sure, s ahead
    std::map<bool, std::pair<int, int>> changed; // the same after 3 minutes, when it goes at least 4 bpm from here
    std::map<bool, double> widths;
    for (const Body &body : bodies) {
        for (int ride = 0; ride < 16; ride++) {
            const bool learned = ride < 4;
            SCOPED_TRACE(testing::Message() << body.name << " " << ride);
            newTrainer(true);
            control.setLearned(PulseModel());
            control.trainingStarted();
            if (learned) {
                learn(body, 1920);
                control.setLearned(PulseModel(control.model()));
                control.trainingStarted();
                now += 60000;
            }
            Person person(trainer, {"", 300, 3, true, 0});
            for (int i = 0; i < ride * 50; i++)
                person.noise();
            Heart heart(body);
            double song = 100;
            int level = 1;
            while (level < 25 && powerOf(song, level + 1) <= body.powerFor(120, song))
                level++;
            trainer.press(level);
            for (int i = 0; i < 130; i++)
                second(heart, person, song + 3 * person.noise());
            ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
            QVector<Said> all;
            int waits = 0;
            for (int i = 0; i < (learned ? 2400 : 900); i++) { // later it knows her
                const int part = i % 300;
                if (part == 0) { // a song, and now and then another target
                    song = 115 + 60 * person.noise();
                    control.setTarget(qRound(140 + 30 * person.noise()));
                    all.clear();
                }
                // She follows for a while and then stays on her level, whatever is said
                const int wanted = resistance.wanted(), set = qRound(trainer.currentResistance().value());
                waits = wanted > 0 && wanted != set && part < 100 ? waits + 1 : 0;
                if (waits == 5)
                    trainer.press(wanted);
                const double pulse = second(heart, person, song + 3 * person.noise());
                ASSERT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
                const int stands = qRound(trainer.currentResistance().value());
                for (const Said &said : qAsConst(all)) {
                    if (said.due != i || said.level != stands)
                        continue;
                    auto &[hits, count] = inside[{said.sure, said.ahead}];
                    hits += qAbs(pulse - said.pulse) <= said.off;
                    count++;
                    if (said.ahead != 180)
                        continue;
                    widths[said.sure] += said.off;
                    if (qAbs(said.change) >= 4) {
                        changed[said.sure].first += qAbs(pulse - said.pulse) <= said.off;
                        changed[said.sure].second++;
                    }
                }
                // What it says for the level she will really have for so long
                if (part >= 20 && part % 10 == 0 && !forecast.way().isEmpty()) {
                    for (int ahead : {45, 90, 180}) {
                        const int at = ahead / 9;
                        all.append({i + ahead, resistance.wanted(), forecast.way().at(at).toPointF().y(), forecast.off().at(at).toDouble(),
                                    control.model().sure(), ahead,
                                    forecast.way().at(at).toPointF().y() - forecast.way().constFirst().toPointF().y()});
                    }
                }
            }
            control.stop();
        }
    }
    ASSERT_EQ(6, inside.size());
    for (const auto &[key, hits] : inside) {
        const double share = 100.0 * hits.first / hits.second;
        std::cout << "FORECAST|" << (key.first ? "knows" : "learns") << "|" << key.second << " s|" << qRound(share) << " % of " << hits.second << std::endl;
        EXPECT_GE(hits.second, 100);
        if (key.second == 180) {
            EXPECT_GE(share, 72) << key.first;
            EXPECT_LE(share, 90) << key.first;
            const auto [ofChanges, changes] = changed[key.first];
            EXPECT_GE(100.0 * ofChanges / changes, 72) << key.first;
            std::cout << "  +- " << widths[key.first] / hits.second << " bpm, after a change " << 100 * ofChanges / changes << " % of " << changes << std::endl;
        } else {
            EXPECT_GE(share, 70) << key.first << " " << key.second;
        }
    }
}

TEST_F(MobeatzPulseForecastTest, ShowsWhereTheAnnouncedLevelLeadsAndWhereThePresentOne) {
    knownAt120(true);
    goOn(40);
    const int stands = resistance.reported();
    ASSERT_GT(resistance.wanted(), stands) << "it has said a higher level";
    ASSERT_FALSE(forecast.way().isEmpty());
    ASSERT_FALSE(forecast.unchanged().isEmpty());
    EXPECT_NEAR(bodies[0].settled(powerOf(100, resistance.wanted()), 100), endOf(forecast.way()), 6);
    EXPECT_NEAR(steady->pulse(), endOf(forecast.unchanged()), 3) << "it has settled there";
    EXPECT_EQ(qRound(endOf(forecast.way())), forecast.landing());
    EXPECT_EQ(0, forecast.way().constFirst().toPointF().x());
    EXPECT_EQ(180, forecast.way().constLast().toPointF().x());
    EXPECT_EQ(forecast.way().size(), forecast.off().size());

    const double first = forecast.course().constFirst().toPointF().x();
    EXPECT_LE(first, -230);
    EXPECT_GE(first, -245);
    EXPECT_EQ(0, forecast.course().constLast().toPointF().x());
    EXPECT_EQ(trainer.currentHeart().value(), forecast.course().constLast().toPointF().y());

    trainer.press(resistance.wanted()); // she sets it: nothing is due any more
    goOn(5);
    EXPECT_FALSE(forecast.way().isEmpty());
    EXPECT_TRUE(forecast.unchanged().isEmpty());
}

TEST_F(MobeatzPulseForecastTest, IsThereForATrainerThatTakesLevels) {
    knownAt120(false);
    trainer.delay = 4; // until it reports the level
    bool due = false;
    for (int i = 0; i < 60; i++) {
        goOn(1);
        EXPECT_TRUE(forecast.active());
        EXPECT_FALSE(forecast.way().isEmpty()) << i;
        due = due || !forecast.unchanged().isEmpty();
    }
    EXPECT_TRUE(due);
    EXPECT_TRUE(forecast.unchanged().isEmpty()) << "it has arrived";
}

TEST_F(MobeatzPulseForecastTest, SaysOnWhichSideOfTheTargetItLands) {
    knownAt120(true);
    trainer.press(7);
    goOn(3);
    const int landing = 145;
    control.setTarget(landing);
    goOn(1);
    ASSERT_NE(0, forecast.landing());
    control.setTarget(forecast.landing());
    goOn(1);
    EXPECT_EQ(0, forecast.side());
    control.setTarget(forecast.landing() + 15);
    goOn(1);
    EXPECT_EQ(-1, forecast.side());
    control.setTarget(forecast.landing() - 15);
    goOn(1);
    EXPECT_EQ(1, forecast.side());
}

TEST_F(MobeatzPulseForecastTest, IsOnlyThereWhileThePulseIsHeld) {
    settings.qsettings.setValue(QStringLiteral("mobeatz/functions/powerHold"), true);
    newTrainer(true);
    learn(bodies[0], 600);
    EXPECT_FALSE(forecast.active()) << "Hand";
    power.setTarget(120);
    power.setMaximumLevel(25);
    ASSERT_TRUE(power.start()) << qPrintable(power.refusal());
    learn(bodies[0], 5);
    EXPECT_FALSE(forecast.active()) << "Watt halten";
    power.stop();
    ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
    learn(bodies[0], 1);
    EXPECT_TRUE(forecast.active());
    control.stop();
    learn(bodies[0], 1);
    EXPECT_FALSE(forecast.active());
}

TEST_F(MobeatzPulseForecastTest, InventsNothing) {
    newTrainer(true);
    learn(bodies[0], 200);
    ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
    learn(bodies[0], 5);
    EXPECT_TRUE(forecast.active());
    EXPECT_TRUE(forecast.way().isEmpty()) << "too few values";
    EXPECT_TRUE(forecast.off().isEmpty());
    EXPECT_EQ(0, forecast.landing());
    EXPECT_EQ("lernt noch", forecast.hint().toStdString());
    EXPECT_GE(forecast.course().size(), 60) << "but what has been is there";
    control.stop();
}

TEST_F(MobeatzPulseForecastTest, WithoutPulseOrWattsThereIsOnlyTheCourse) {
    knownAt120(true);
    goOn(20);
    ASSERT_FALSE(forecast.way().isEmpty());
    EXPECT_FALSE(forecast.notable());
    const auto without = [&](bool pulse, bool watts) {
        for (int i = 0; i < 12; i++) {
            trainer.second();
            trainer.setHeart(pulse ? 120 + i % 2 : 0);
            if (watts)
                trainer.setWatts(powerOf(100, trainer.currentResistance().value()));
            now += 1000;
            tick();
            forecast.update(live, control, power, resistance, now);
        }
        ASSERT_EQ(Control::Active, control.state()) << qPrintable(control.lastText());
        EXPECT_TRUE(forecast.way().isEmpty());
        EXPECT_FALSE(forecast.course().isEmpty());
        EXPECT_TRUE(forecast.notable()) << qPrintable(control.status());
    };
    without(false, true);
    goOn(20);
    EXPECT_FALSE(forecast.way().isEmpty());
    without(true, false);
}

TEST_F(MobeatzPulseForecastTest, TheAxisHoldsAllOfItAtOnce) {
    knownAt120(true);
    for (const int target : {145, 100, 155, 120}) {
        control.setTarget(target);
        for (int second = 0; second < 40; second++) {
            goOn(1);
            ASSERT_FALSE(forecast.way().isEmpty());
            double lowest = target - forecast.window(), highest = target + forecast.window();
            for (int i = 0; i < forecast.way().size(); i++) {
                const double pulse = forecast.way().at(i).toPointF().y(), off = forecast.off().at(i).toDouble();
                lowest = qMin(lowest, pulse - off);
                highest = qMax(highest, pulse + off);
            }
            EXPECT_LE(forecast.lowest(), lowest) << target << ", " << second << " s";
            EXPECT_GE(forecast.highest(), highest) << target << ", " << second << " s";
        }
    }
    EXPECT_LT(forecast.highest() - forecast.lowest(), 45) << "and it gets smaller again";
}

TEST_F(MobeatzPulseForecastTest, WaitsUntilTheCadenceIsEvenAgain) {
    const QString waits = QStringLiteral("Wartet, bis dein Tritt gleichmäßig ist");
    knownAt120(true);
    goOn(20);
    ASSERT_FALSE(forecast.way().isEmpty());
    for (int i = 0; i < 4; i++) { // a spurt
        goOn(1, 118);
        EXPECT_TRUE(forecast.way().isEmpty()) << i;
        EXPECT_EQ(0, forecast.landing());
        EXPECT_EQ("", forecast.hint().toStdString()) << "the status says it";
        EXPECT_TRUE(forecast.description().contains("Tritt")) << qPrintable(forecast.description());
        EXPECT_EQ(waits.toStdString(), control.status().toStdString());
        EXPECT_TRUE(forecast.notable());
    }
    goOn(10);
    EXPECT_FALSE(forecast.way().isEmpty());
    EXPECT_NE(waits.toStdString(), control.status().toStdString());

    goOn(3, 80); // slower for good
    EXPECT_TRUE(forecast.way().isEmpty());
    goOn(8, 80);
    ASSERT_FALSE(forecast.way().isEmpty());
    EXPECT_NEAR(bodies[0].settled(powerOf(80, resistance.wanted()), 80), endOf(forecast.way()), 8) << "for the new cadence";
    control.stop();
}

TEST_F(MobeatzPulseForecastTest, IsNewAtMostOnceASecond) {
    knownAt120(true);
    QSignalSpy changes(&forecast, &PulseForecast::changed);
    const qint64 from = now;
    for (int i = 1; i <= 50; i++) { // as often as the app looks
        now = from + i * 200;
        tick();
        forecast.update(live, control, power, resistance, now);
    }
    EXPECT_GE(changes.count(), 9);
    EXPECT_LE(changes.count(), 11);
}

TEST_F(MobeatzPulseForecastTest, ItsPlaceIsStored) {
    EXPECT_EQ("bar", forecast.place().toStdString());
    QSignalSpy changes(&forecast, &PulseForecast::placeChanged);
    forecast.setPlace("strip");
    EXPECT_EQ(1, changes.count());
    EXPECT_EQ("strip", PulseForecast().place().toStdString());
    forecast.setPlace("nonsense");
    EXPECT_EQ("strip", forecast.place().toStdString());
    forecast.setPlace("off");
    EXPECT_EQ("off", PulseForecast().place().toStdString());
}

} // namespace
