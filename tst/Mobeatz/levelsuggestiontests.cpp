#include "bikeride.h"
#include "statictrainer.h"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace {

class MobeatzLevelSuggestionTest : public BikeRide {
  protected:
    void tapMusic(double bpm) {
        switchOn("musicBeat", true);
        ride(1);
        double clock = 1000;
        live.musicBeat()->setClock([&clock] { return clock; });
        live.musicBeat()->update(live, &bike);
        for (int i = 0; i < 6; i++, clock += 60 / bpm)
            live.musicBeat()->tap();
        live.musicBeat()->setClock(&MusicBeat::clock);
    }
};

TEST_F(MobeatzLevelSuggestionTest, NamesTheLevelForTheChosenColorOnceItKnowsTheBike) {
    ride(10, 30, 85);
    EXPECT_EQ(LevelSuggestion::Off, suggestion.state()) << "no color chosen";
    EXPECT_EQ("", suggestion.text());
    live.cycling()->choose(4); // 196 W, that is level 41 at 85 rpm
    ride(20);
    EXPECT_EQ(LevelSuggestion::Learning, suggestion.state());
    EXPECT_EQ(0, suggestion.targetLevel());
    EXPECT_EQ(0, suggestion.confidence());
    EXPECT_EQ("Stufe, lernt noch", suggestion.text());
    learn();
    ride(6, 36, 85);
    ASSERT_EQ(LevelSuggestion::Ready, suggestion.state());
    EXPECT_EQ(36, suggestion.level());
    EXPECT_NEAR(41, suggestion.targetLevel(), 1);
    EXPECT_NEAR(1, reached(85), 0.03);
    EXPECT_EQ(QStringLiteral("Zielstufe %1, noch +%2").arg(suggestion.targetLevel()).arg(suggestion.targetLevel() - 36), suggestion.text());
    EXPECT_GT(suggestion.confidence(), 0.94);
    ride(1, suggestion.targetLevel(), 85);
    EXPECT_EQ(QStringLiteral("Zielstufe %1, passt").arg(suggestion.targetLevel()), suggestion.text());
    ride(1, suggestion.targetLevel() + 4, 85);
    EXPECT_EQ(QStringLiteral("Zielstufe %1, noch −4").arg(suggestion.targetLevel()), suggestion.text());
    EXPECT_TRUE(bike.asked.isEmpty()) << "the person turns the knob, nothing goes to the bike";
}

TEST_F(MobeatzLevelSuggestionTest, NamesNoLevelBeyondWhatItKnows) {
    for (const double level : {20, 24, 28})
        for (const double cadence : {70, 85})
            ride(20, level, cadence);
    live.cycling()->choose(5); // 224 W at 85 rpm, level 45
    ride(5);
    EXPECT_EQ(LevelSuggestion::Learning, suggestion.state()) << suggestion.targetLevel();
    EXPECT_EQ(0, suggestion.targetLevel());
    live.cycling()->choose(1); // 100 W, level 25
    ride(1);
    EXPECT_EQ(LevelSuggestion::Ready, suggestion.state());
    EXPECT_NEAR(1, reached(85), 0.03);
}

TEST_F(MobeatzLevelSuggestionTest, IsForTheCadenceOfTheMusicOrForThatOfNow) {
    learn();
    live.cycling()->choose(2); // 131 W
    ride(8, 28, 70);
    ASSERT_EQ(LevelSuggestion::Ready, suggestion.state());
    EXPECT_FALSE(suggestion.fromMusic());
    EXPECT_NEAR(70, suggestion.cadence(), 0.5);
    EXPECT_NEAR(1, reached(70), 0.03);
    tapMusic(170);
    ride(1);
    EXPECT_TRUE(suggestion.fromMusic());
    EXPECT_NEAR(85, suggestion.cadence(), 0.5);
    ASSERT_EQ(LevelSuggestion::Ready, suggestion.state());
    EXPECT_NEAR(1, reached(85), 0.03);
    ride(6, 28, 0); // also before the first turn of the pedals
    EXPECT_EQ(LevelSuggestion::Ready, suggestion.state());
    switchOn("musicBeat", false);
    live.musicBeat()->update(live, &bike);
    ride(1);
    EXPECT_EQ(LevelSuggestion::Off, suggestion.state()) << "stands, and no music";
}

TEST_F(MobeatzLevelSuggestionTest, BeginsWithWhatEarlierRidesHaveTaught) {
    learn();
    bike.setPaused(true); // the end of a ride
    tick(live, &bike);
    LiveState later;
    TestBike other("BIKE 7"); // another one of the same model
    later.update(&other);
    later.cycling()->choose(3); // 166 W
    for (int i = 0; i < 3; i++) {
        other.send();
        tick(later, &other);
    }
    ASSERT_EQ(LevelSuggestion::Ready, later.levelSuggestion()->state());
    EXPECT_NEAR(166, other.curve(later.levelSuggestion()->targetLevel(), 85), 5);
    TestBike unknown("IC7-BIKE-1");
    for (int i = 0; i < 3; i++) {
        unknown.send();
        tick(later, &unknown);
    }
    EXPECT_EQ(LevelSuggestion::Learning, later.levelSuggestion()->state());
}

// Two bikes of one model never give quite the same
TEST_F(MobeatzLevelSuggestionTest, SoonFollowsTheBikeOfToday) {
    for (int i = 0; i < 3; i++)
        learn();
    TestBike today("BIKE 2");
    today.curve = [](double level, double cadence) { return 1.1 * BikeSimulation::powerAt(level, cadence); };
    today.level = 25; // far from the one it will name
    ridden = &today;
    live.cycling()->choose(4);
    ride(2);
    ASSERT_EQ(LevelSuggestion::Ready, suggestion.state());
    const double unsure = suggestion.confidence();
    EXPECT_LT(unsure, 0.91) << "it has not seen what this one gives";
    ride(20);
    ASSERT_EQ(LevelSuggestion::Ready, suggestion.state());
    EXPECT_NEAR(1, reached(85), 0.03);
    EXPECT_GT(suggestion.confidence(), 0.94);
}

// "BIKE 1" may be the name of quite another bike
TEST_F(MobeatzLevelSuggestionTest, BeginsAnewOnABikeThatGivesSomethingElse) {
    learn();
    live.cycling()->choose(4);
    TestBike other("BIKE 1");
    other.curve = [](double level, double cadence) { return 0.6 * BikeSimulation::powerAt(level, cadence); };
    ridden = &other;
    ride(20, 40, 85);
    EXPECT_EQ(LevelSuggestion::Learning, suggestion.state());
    for (const double level : {40, 50, 60, 70})
        for (const double cadence : {70, 85})
            ride(20, level, cadence);
    ASSERT_EQ(LevelSuggestion::Ready, suggestion.state());
    EXPECT_NEAR(1, reached(85), 0.03);
}

TEST_F(MobeatzLevelSuggestionTest, IsOffWithoutBikeOrLevelOrFunction) {
    learn();
    live.cycling()->choose(3);
    ride(5);
    ASSERT_EQ(LevelSuggestion::Ready, suggestion.state());

    bike.online = false; // Verbindungslücke
    ride(1);
    EXPECT_EQ(LevelSuggestion::Off, suggestion.state());
    bike.online = true;
    ride(1);
    EXPECT_EQ(LevelSuggestion::Ready, suggestion.state());

    switchOn("levelSuggestion", false);
    ride(1);
    EXPECT_EQ(LevelSuggestion::Off, suggestion.state());
    EXPECT_EQ(QString(), suggestion.text());
    EXPECT_EQ(0, suggestion.targetLevel());
    switchOn("levelSuggestion", true);

    StaticTrainer elliptical(150, 120, 60, 8);
    tick(live, &elliptical);
    EXPECT_EQ(LevelSuggestion::Off, suggestion.state());
    TestBike silent;
    silent.sendsLevel = false;
    for (int i = 0; i < 3; i++) {
        silent.send();
        tick(live, &silent);
    }
    EXPECT_EQ(LevelSuggestion::Off, suggestion.state());
}

TEST_F(MobeatzLevelSuggestionTest, LearnsNothingWhileItIsSwitchedOff) {
    switchOn("levelSuggestion", false);
    learn();
    bike.setPaused(true);
    ride(1);
    EXPECT_TRUE(settings.qsettings.allKeys().filter(QStringLiteral("_model")).isEmpty());
}

// ---- Numbers

/** A class: every two or three minutes another color and another song. The person turns to the suggested level, and by
    feel as long as there is none. */
class MobeatzLevelSuggestionRideTest : public BikeRide {
  protected:
    quint32 seed = 7;
    double sway = 0;
    int highest = 100; // level of the bike
    struct Result {
        int first = -1, ready = 0, seconds = 0, changes = 0;
        QVector<double> off; // of the target, on the suggested level at the wanted cadence
        QVector<double> sureOff; // the same while it does not say "etwa"
    };

    double noise() {
        seed = quint32(quint64(seed) * 16807 % 2147483647);
        return seed / 2147483647.0 - 0.5;
    }
    Result train() {
        struct Song {
            int seconds, cadence, zone, taps;
        };
        Result result;
        int before = 0;
        for (const Song &song : QVector<Song>{{180, 85, 1, 1}, {180, 90, 2, 1}, {120, 70, 3, 1}, {120, 90, 2, 2}, {120, 95, 4, 1},
                                              {120, 85, 2, 1}, {180, 65, 3, 3}, {120, 90, 2, 1}, {90, 100, 4, 1}, {120, 80, 2, 3},
                                              {120, 95, 5, 1}, {180, 80, 3, 1}, {120, 85, 1, 1}}) {
            live.cycling()->trainingFinished();
            for (int i = 0; i < song.taps; i++)
                live.cycling()->choose(song.zone);
            const double target = live.cycling()->targetPower();
            for (int second = 0; second < song.seconds; second++) {
                sway = sway * 0.9 + noise();
                bike.cadence += (song.cadence + sway - bike.cadence) * 0.3;
                bike.send();
                tick(live, &bike);
                now += 800;
                result.seconds++;
                const bool ready = suggestion.state() == LevelSuggestion::Ready;
                // Until the cadence has settled the suggestion is for another one
                if (ready && second >= 15) {
                    result.off.append(std::abs(bike.curve(suggestion.targetLevel(), song.cadence) / target - 1));
                    if (!suggestion.text().contains(QStringLiteral("etwa")))
                        result.sureOff.append(result.off.last());
                    result.changes += before > 0 && before != suggestion.targetLevel();
                    before = suggestion.targetLevel();
                } else {
                    before = 0;
                }
                if (ready) {
                    result.ready++;
                    if (result.first < 0)
                        result.first = result.seconds;
                }
                if (second % 5 == 4 && second >= 9 && ready)
                    bike.level = suggestion.targetLevel();
                else if (second == 4 && !ready) // by feel, up to 20 % off
                    bike.level = qBound(1, qRound(bike.level * std::pow(target / bike.curve(bike.level, song.cadence), 0.7) *
                                                  (1 + 0.4 * noise())), highest);
            }
        }
        std::sort(result.off.begin(), result.off.end());
        std::sort(result.sureOff.begin(), result.sureOff.end());
        return result;
    }
    static double part(const Result &result, double share) {
        return result.off.isEmpty() ? 1 : result.off.at(int(share * (result.off.size() - 1)));
    }
};

TEST_F(MobeatzLevelSuggestionRideTest, ComesNearTheTargetOnSeveralBikes) {
    struct Kind {
        const char *name;
        std::function<double(double, double)> curve;
        double usual = 0.03, seldom = 0.06; // off the target, in the middle and in 95 % of the time
    };
    // All with 160 W on level 31 at 91 rpm. The real curve of a bike is not known. The last one is not what PowerModel
    // reckons with
    const auto curve = [](double levels, double cadences) {
        return [=](double level, double cadence) {
            return 160 * std::pow(cadence / 91, cadences) * (0.15 + std::pow(level / 31, levels)) / 1.15;
        };
    };
    int number = 0;
    for (const Kind &kind : {Kind{"IC6 (Simulator)", &BikeSimulation::powerAt}, Kind{"gerade", curve(1, 1)},
                             Kind{"steil", curve(2, 1.5)}, Kind{"steil, Tritt^2,5", curve(2, 2.5), 0.05, 0.08}}) {
        for (const char *ride : {"erste Fahrt", "zweite Fahrt", "anderes Rad +10 %", "anderes Rad -10 %"}) {
            SCOPED_TRACE(testing::Message() << kind.name << ", " << ride);
            if (ride == QLatin1String("erste Fahrt"))
                number++;
            const double more = QLatin1String(ride).contains(QLatin1String("+")) ? 1.1 : QLatin1String(ride).contains(QLatin1String("-")) ? 0.9 : 1;
            tick(live, nullptr); // disconnected
            bike.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("KIND%1 1").arg(QChar('A' + number)), 0);
            bike.curve = [=](double level, double cadence) { return more * kind.curve(level, cadence); };
            bike.level = 20;
            const Result result = train();
            std::cout << kind.name << ", " << ride << ": ab " << result.first << " s, " << 100 * result.ready / result.seconds
                      << " % der Zeit, Abweichung Median " << 100 * part(result, 0.5) << " %, 95 % " << 100 * part(result, 0.95)
                      << " %, höchste " << 100 * part(result, 1) << " %, Wechsel " << result.changes << std::endl;
            EXPECT_LE(part(result, 0.5), kind.usual);
            EXPECT_LE(part(result, 0.95), kind.seldom);
            EXPECT_GE(result.sureOff.size(), result.off.size() * 0.9) << "with 100 levels it is sure";
            EXPECT_LE(result.changes, 45) << "in 28 minutes, while the color stays";
            const bool first = ride == QLatin1String("erste Fahrt");
            EXPECT_GE(result.ready, result.seconds * (first ? 0.3 : 0.9));
            if (!first)
                EXPECT_LE(result.first, 10);
        }
    }
}

// One level is a lot of power there: the best one is often 5 % off, and some are far more
TEST_F(MobeatzLevelSuggestionRideTest, SaysAboutOnABikeWithFewLevels) {
    const auto curve = [](double levels, double cadences) {
        return [=](double level, double cadence) {
            return 160 * std::pow(cadence / 91, cadences) * (0.15 + std::pow(level / 31, levels)) / 1.15;
        };
    };
    int number = 0;
    for (const int levels : {24, 32}) {
        for (const auto &kind : QVector<std::function<double(double, double)>>{&BikeSimulation::powerAt, curve(1, 1), curve(2, 1.5), curve(2, 2.5)}) {
            number++;
            for (const double more : {1.0, 1.0, 1.1, 0.9}) { // two rides, then two other bikes of the model
                SCOPED_TRACE(testing::Message() << levels << " levels, bike " << number << " x " << more);
                tick(live, nullptr); // disconnected
                bike.highest = highest = levels;
                bike.bluetoothDevice = QBluetoothDeviceInfo(QBluetoothAddress(quint64(1)), QStringLiteral("GROB%1 1").arg(QChar('A' + number)), 0);
                bike.curve = [=](double level, double cadence) { return more * kind(level * 100 / levels, cadence); };
                bike.level = levels / 5;
                const Result result = train();
                const double sure = result.sureOff.isEmpty() ? 0 : result.sureOff.at(int(0.95 * (result.sureOff.size() - 1)));
                std::cout << levels << " Stufen, Rad " << number << " x " << more << ": Abweichung Median " << 100 * part(result, 0.5)
                          << " %, 95 % " << 100 * part(result, 0.95) << " %, höchste " << 100 * part(result, 1) << " %. Ohne etwa "
                          << 100 * result.sureOff.size() / qMax(1, result.off.size()) << " % der Zeit, davon 95 % " << 100 * sure
                          << " %, höchste " << (result.sureOff.isEmpty() ? 0 : 100 * result.sureOff.constLast()) << " %" << std::endl;
                EXPECT_LE(part(result, 0.5), 0.1);
                EXPECT_LE(sure, 0.11) << "else it has to say about";
            }
        }
    }
}

} // namespace
