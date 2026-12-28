#include "body.h"
#include "levelguide.h"
#include "powertraining.h"
#include "studioperson.h"

#include <QBluetoothDeviceInfo>
#include <QSignalSpy>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>

// When the person hears the level for a new pace (Halbautomatik): trainings of 30 minutes as in studioperson.h, with
// short spurts in some of them. RIDE lines are the measurements.

namespace {

/** Watt halten on a trainer that the app knows: 120 W are level 8 at 60 rpm and level 4 at 85 rpm. */
class MobeatzNewPaceTest : public PowerTraining {
  protected:
    LevelGuide guide;
    QStringList heard; // "7 8-4": s after the pace changed, from level 8 to 4
    int second = 0;

    MobeatzNewPaceTest() {
        QObject::connect(&guide, &LevelGuide::due, [this](int from, int to) {
            heard.append(QStringLiteral("%1 %2-%3").arg(second).arg(from).arg(to));
        });
    }
    void beginAt(int level, double cadence) {
        trainer.takesLevels = false;
        learn();
        trainer.press(level);
        trainer.cadence = cadence;
        run(30);
        ASSERT_TRUE(control.start()) << qPrintable(control.refusal());
        pedal(cadence, 60);
        ASSERT_EQ("", take());
    }
    /** From the first second of this cadence on. */
    void pedal(double cadence, int seconds) {
        trainer.cadence = cadence;
        for (second = 1; second <= seconds; second++) {
            run(1);
            guide.update(resistance, now, false, control.pace());
        }
    }
    std::string take() {
        const QStringList all = heard;
        heard.clear();
        return all.join(QStringLiteral(", ")).toStdString();
    }
};

TEST_F(MobeatzNewPaceTest, FasterForGoodIsToldOnceAsSoonAsItIsEven) {
    beginAt(8, 60);
    pedal(85, 15);
    EXPECT_EQ("6 8-4", take());
    trainer.press(4);
    pedal(85, 120);
    EXPECT_EQ("", take());
}

TEST_F(MobeatzNewPaceTest, SlowerForGoodIsToldJustAsSoon) {
    beginAt(4, 85);
    pedal(60, 15);
    EXPECT_EQ("6 4-8", take());
    trainer.press(8);
    pedal(60, 120);
    EXPECT_EQ("", take());
}

TEST_F(MobeatzNewPaceTest, AFewFastOrSlowStrokesAreNeitherToldNorShown) {
    beginAt(8, 60);
    QSignalSpy shown(&resistance, &ResistanceControl::wantedChanged);
    for (const int seconds : {1, 2, 3, 4, 5}) {
        for (const double cadence : {75.0, 85.0, 100.0, 45.0}) {
            pedal(cadence, seconds);
            pedal(60, 25);
            EXPECT_EQ("", take()) << cadence << " rpm for " << seconds << " s";
        }
    }
    EXPECT_EQ(0, shown.count());
}

TEST_F(MobeatzNewPaceTest, ALevelThatFitsTheNewPaceAsWellIsNotToldAgain) {
    trainer.perLevel = 0.6;
    control.setTarget(190);
    beginAt(4, 60); // 192 W
    pedal(69, 60);  // 221 W, on level 3 179 W
    EXPECT_EQ("6 4-3", take().substr(0, 5)) << "that is nearer";
    trainer.press(3);
    pedal(69, 60);
    pedal(78, 60); // 203 W, on level 2 156 W
    EXPECT_EQ("", take());
}

TEST_F(MobeatzNewPaceTest, OneWhoStopsFarBeforeTheLevelIsToldAgain) {
    beginAt(8, 60);
    pedal(110, 8); // level 2 are 121 W, but so fast the app has never seen her
    EXPECT_EQ("6 8-5", take());
    trainer.press(6); // 187 W
    pedal(110, 60);
    EXPECT_NE("", take()) << "more than 50 W too much";
}

TEST_F(MobeatzNewPaceTest, OneWhoNeverPedalsEvenlyIsToldInTheEnd) {
    beginAt(8, 60);
    for (int i = 0; i < 10 && heard.isEmpty(); i++) {
        pedal(92, 1);
        pedal(80, 1);
    }
    EXPECT_FALSE(heard.isEmpty());
}

TEST_F(MobeatzNewPaceTest, AtTheHighestPulseNothingWaitsForAnEvenPace) {
    settings.qsettings.setValue(HeartZones::maximumKey, 180);
    settings.qsettings.sync();
    trainer.setHeart(180);
    beginAt(8, 60);
    pedal(85, 4);
    EXPECT_TRUE(QString::fromStdString(take()).startsWith("2 8-")) << "before the pace is even";
}

/** Short changes of the cadence that mean nothing: s into the song, how long, how many rpm. */
struct Spurt {
    int at, seconds;
    double faster;
};
const Spurt spurts[] = {{75, 2, 30}, {100, 5, 35}, {125, 4, -30}, {150, 3, 45}, {175, 5, 25}};

/** What she heard, and when. */
struct Told {
    struct Sentence {
        int second, from, to;
        bool urgent; // the pulse was much too high
    };
    QVector<Sentence> all;
    /** s from each new song to the first sentence, only those within 45 s. */
    QVector<int> waits(int songs) const {
        QVector<int> waits;
        int song = 0;
        for (const Sentence &one : all) {
            if (one.second / songs > song) {
                song = one.second / songs;
                if (one.second % songs <= 45)
                    waits.append(one.second % songs);
            }
        }
        return waits;
    }
    /** Within 15 s from the begin of a spurt, without a pulse that is much too high. */
    int needless(int songs) const {
        return std::count_if(all.begin(), all.end(), [&](const Sentence &one) {
            return !one.urgent && std::any_of(std::begin(spurts), std::end(spurts), [&](const Spurt &spurt) {
                const int since = one.second % songs - spurt.at;
                return since >= 0 && since < 15;
            });
        });
    }
};

double spurtAt(int second, int songs) {
    for (const Spurt &spurt : spurts) {
        const int since = second % songs - spurt.at;
        if (since >= 0 && since < spurt.seconds)
            return spurt.faster;
    }
    return 0;
}

QString line(const char *what, const char *who, int songs, bool spurting, const Told &told) {
    QVector<int> waits = told.waits(songs);
    double sum = 0;
    int most = 0;
    for (const int wait : waits) {
        sum += wait;
        most = qMax(most, wait);
    }
    return QStringLiteral("RIDE|%1|%2|%3 s|%4|sentences %5|new songs told %6 of %7|mean %8 s|longest %9 s|")
               .arg(what, who).arg(songs).arg(spurting ? "spurts" : "calm").arg(told.all.size()).arg(waits.size())
               .arg((studioMinutes * 60 - 1) / songs).arg(waits.isEmpty() ? 0 : sum / waits.size(), 0, 'f', 1).arg(most) +
           QStringLiteral("needless %1").arg(spurting ? told.needless(songs) : 0);
}

class MobeatzNewPacePowerRide : public PowerTraining {
  protected:
    Told ride(int songs, double uneven, bool spurting) {
        LevelGuide guide;
        Person person(trainer, {"", songs, uneven, true, 0});
        Told told;
        int second = 0, inside = 0;
        QObject::connect(&guide, &LevelGuide::due, [&](int from, int to) {
            told.all.append({second, from, to, false});
            person.told(to);
        });
        trainer.cadence = 88;
        trainer.press(13);
        run(10);
        EXPECT_TRUE(control.start()) << qPrintable(control.refusal());
        for (; second < studioMinutes * 60; second++) {
            person.second();
            trainer.cadence = person.cadence(second) + (spurting ? spurtAt(second, songs) : 0);
            run(1);
            guide.update(resistance, now, false, control.pace());
            inside += qAbs(trainer.power(trainer.currentResistance().value()) - 160) <= 16;
        }
        control.stop();
        std::cout << line("Watt", uneven > 3 ? "uneven" : "even", songs, spurting, told).toStdString() << "|inside "
                  << 100 * inside / second << " %" << std::endl;
        return told;
    }
};

TEST_F(MobeatzNewPacePowerRide, ToldSoonAndNotForASpurt) {
    ticks = 1;
    trainer.takesLevels = false;
    trainer.basis = 0.3;
    trainer.perLevel = 0.12;
    control.setMaximumLevel(25);
    control.setTarget(160);
    ride(240, 3, false); // it gets to know the trainer
    for (const int songs : {240, 180, 120}) {
        for (const double uneven : {3.0, 6.0}) {
            const Told told = ride(songs, uneven, false);
            const QVector<int> waits = told.waits(songs);
            EXPECT_GE(waits.size(), 1800 / songs - 2);
            EXPECT_LE(std::count_if(waits.begin(), waits.end(), [](int wait) { return wait > 10; }), 1);
            EXPECT_LE(told.all.size(), 2 * waits.size()) << "one for each song, and now and then a correction";
            if (songs == 240)
                EXPECT_EQ(0, ride(songs, uneven, true).needless(songs));
        }
    }
}

const Body bodies[] = {
    {"usual", 320, 20, 10, 25, 40, 8},
    {"quick pulse", 320, 20, 3, 12, 18, 8},
    {"slow pulse", 320, 20, 20, 70, 100, 8},
    {"pulse by the legs", 380, 50, 10, 25, 40, 8},
    {"strong answer", 220, 15, 10, 25, 40, 8},
};

class MobeatzNewPacePulseRide : public PulseTraining, public testing::WithParamInterface<Body> {
  protected:
    static constexpr int target = 145;
    int over10 = 0;
    double most = 0;

    void second(Heart &heart, Person &person, double cadence) {
        const double power = cadence * (0.3 + 0.12 * trainer.currentResistance().value());
        const double pulse = heart.second(power, cadence);
        trainer.second();
        trainer.setCadence(cadence);
        trainer.setWatts(power * (1 + 0.04 * person.noise()));
        trainer.setHeart(qRound(pulse + 0.8 * std::sin(trainer.clock / 7.0) + person.noise()));
        now += 1000;
        tick();
        over10 += pulse > target + 10;
        most = qMax(most, pulse - target);
    }
    void learn(int songs) {
        Person person(trainer, {"", songs, 3, true, 0});
        Heart heart(GetParam());
        const int levels[] = {5, 9, 7, 11, 6, 8, 12, 4};
        for (int i = 0; i < 1920; i++) {
            trainer.press(levels[i / 240 % 8]);
            second(heart, person, person.cadence(i));
        }
        control.setLearned(PulseModel(control.model()));
        control.trainingStarted();
        now += 60000;
    }
    Told ride(int songs, bool spurting) {
        LevelGuide guide;
        Person person(trainer, {"", songs, 3, true, 0});
        Heart heart(GetParam());
        Told told;
        int at = 0, inside = 0;
        QObject::connect(&guide, &LevelGuide::due, [&](int from, int to) {
            told.all.append({at, from, to, trainer.currentHeart().value() > target + 8});
            person.told(to);
        });
        int level = 1;
        while (level < 25 && 88 * (0.3 + 0.12 * (level + 1)) <= GetParam().powerFor(target - 5, 88))
            level++;
        trainer.press(level);
        for (int i = 0; i < 480; i++)
            second(heart, person, 88 + 3 * person.noise());
        EXPECT_TRUE(control.start()) << qPrintable(control.refusal());
        over10 = 0;
        most = 0;
        for (; at < studioMinutes * 60; at++) {
            person.second();
            second(heart, person, person.cadence(at) + (spurting ? spurtAt(at, songs) : 0));
            guide.update(resistance, now, control.urgent(), power.pace());
            inside += qAbs(heart.pulse() - target) <= 5;
        }
        control.stop();
        std::cout << line("Puls", GetParam().name, songs, spurting, told).toStdString() << "|inside " << 100 * inside / at
                  << " %|over 10: " << over10 << " s|most " << std::fixed << std::setprecision(1) << most << std::defaultfloat << std::endl;
        return told;
    }
};

TEST_P(MobeatzNewPacePulseRide, ToldSoonAndNotForASpurt) {
    control.setTarget(target);
    control.setMaximumLevel(25);
    settings.qsettings.setValue(HeartZones::maximumKey, 185);
    trainer.takesLevels = false;
    trainer.sends = PulseTrainer::None;
    learn(240);
    for (const int songs : {240, 180, 120}) {
        ride(songs, false);
        if (songs == 240)
            EXPECT_EQ(0, ride(songs, true).needless(songs));
    }
}
INSTANTIATE_TEST_SUITE_P(Persons, MobeatzNewPacePulseRide, testing::ValuesIn(bodies));

} // namespace
