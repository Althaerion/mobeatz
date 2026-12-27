#include "Tools/testsettings.h"
#include "livestate.h"
#include "statictrainer.h"
#include "testmusic.h"

#include <QTest>
#include <gtest/gtest.h>

namespace {

/** A bike, else like StaticTrainer. */
class StaticBike : public StaticTrainer {
  public:
    using StaticTrainer::StaticTrainer;
    BLUETOOTH_TYPE deviceType() override { return BIKE; }
};

/** A phone that hears the music of the test. */
struct Phone : SoundInput {
    QString trouble;    ///< a headset, for example
    bool asks = false;  ///< the person has not allowed it yet
    State now = Off;
    QString why;
    int starts = 0;
    bool inTraining = false;
    QVector<SoundPiece> heard;

    QString obstacle() const override { return trouble; }
    void start(bool training) override {
        starts++;
        inTraining = training;
        now = asks ? Asking : On;
    }
    void stop() override { now = Off; }
    State state() override { return now; }
    QString problem() const override { return why; }
    QVector<SoundPiece> read() override {
        const QVector<SoundPiece> all = heard;
        heard.clear();
        return all;
    }
};

class MobeatzMusicBeatTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzMusicBeat")};
    QScopedPointer<LiveState> live;
    StaticBike bike{150, 130, 82, 20};
    StaticTrainer crosstrainer{150, 130, 82, 20};
    StaticTrainer *trainer = nullptr;
    Phone *phone = new Phone;       ///< its microphone
    Phone *phoneSound = new Phone;  ///< what it plays itself
    MusicBeat *music = nullptr;
    double now = 1000;
    int second = 0;
    bool visible = true;

    MobeatzMusicBeatTest() {
        settings.qsettings.clear();
        settings.activate();
        switchOn(true);
        live.reset(new LiveState);
        music = live->musicBeat();
        music->setMicrophone(phone);
        music->setPhoneSound(phoneSound);
        music->setClock([this] { return now; });
        update();
    }
    void switchOn(bool on) { settings.qsettings.setValue(QStringLiteral("mobeatz/functions/musicBeat"), on); }
    void update() {
        live->update(trainer);
        music->update(*live, trainer, visible);
    }
    void train(StaticTrainer &with) {
        trainer = &with;
        with.setMotion(20, 82);
        for (int i = 0; i < 3; i++)
            wait(1);
        ASSERT_TRUE(live->running() && live->seconds() > 0);
    }
    void pause() { trainer->setPaused(true); }
    void wait(double seconds) {
        for (double passed = 0; passed < seconds; passed += 1) {
            now += 1;
            if (trainer && !trainer->isPaused())
                trainer->setSeconds(++second);
            update();
        }
    }
    void hear(const TestMusic &sound) { hear(sound, phone); }
    void hear(const TestMusic &sound, Phone *with) {
        const int piece = TestMusic::rate / 5; // every 200 ms
        for (size_t i = 0; i + piece <= sound.samples.size(); i += piece) {
            with->heard.append({std::vector<float>(sound.samples.begin() + long(i), sound.samples.begin() + long(i) + piece),
                                 double(TestMusic::rate), now});
            now += 0.2;
            update();
        }
    }
    void tap(double bpm, int times = 6) {
        now += 5; // a new row
        for (int i = 0; i < times; i++) {
            music->tap();
            now += 60 / bpm;
        }
        update();
    }
    bool listens() const { return music->source() == MusicBeat::Microphone && phone->now != SoundInput::Off; }
    QVector<int> cadences() const {
        QVector<int> rounded;
        for (const QVariant &cadence : music->cadences())
            rounded.append(qRound(cadence.toDouble()));
        return rounded;
    }
    QString shown() const { return live->metric(QStringLiteral("musicBeat"))->text(); }
};

} // namespace

// ---- What there is to know

TEST_F(MobeatzMusicBeatTest, TheMicrophoneFindsTheBeatAndAFieldShowsIt) {
    train(bike);
    music->setPageOpen(true);
    music->useMicrophone();
    EXPECT_EQ(QStringLiteral("–"), shown());
    hear(TestMusic().play(TestMusic::Rock, 128, 7));
    live->update(trainer);
    EXPECT_NEAR(128, music->bpm(), 1);
    EXPECT_GE(music->confidence(), BeatTracker::sure);
    EXPECT_EQ(QVector<int>{64}, cadences());
    EXPECT_EQ(QStringLiteral("128"), shown());
    EXPECT_TRUE(live->metric(QStringLiteral("musicBeat"))->offered());
}

TEST_F(MobeatzMusicBeatTest, ABeatThatIsLostStaysForSomeSeconds) {
    train(bike);
    music->setPageOpen(true);
    music->useMicrophone();
    hear(TestMusic().play(TestMusic::Rock, 100, 7));
    hear(TestMusic().silence(6));
    EXPECT_NEAR(100, music->bpm(), 1);
    hear(TestMusic().silence(9));
    EXPECT_TRUE(qIsNaN(music->bpm()));
    EXPECT_EQ(QVector<int>(), cadences());
    EXPECT_TRUE(listens());
}

TEST_F(MobeatzMusicBeatTest, TappingGivesTheBeatWithoutAnyDevice) {
    tap(96);
    EXPECT_NEAR(96, music->bpm(), 0.5);
    EXPECT_EQ(QVector<int>{96}, cadences());
    EXPECT_EQ(0, phone->starts);
    EXPECT_EQ(MusicBeat::Taps, music->source());
}

// ---- The cadence

TEST_F(MobeatzMusicBeatTest, FitsHalfSingleAndDoubleBetweenFiftyAndAHundredTen) {
    const QVector<QPair<double, QVector<int>>> examples{
        {40, {80}}, {49, {98}}, {50, {50, 100}}, {55, {55, 110}}, {56, {56}}, {72, {72}}, {99, {99}},
        {100, {50, 100}}, {104, {52, 104}}, {110, {55, 110}}, {112, {56}}, {128, {64}}, {150, {75}}, {174, {87}}, {200, {100}}};
    for (const auto &example : examples) {
        tap(example.first);
        EXPECT_EQ(example.second, cadences()) << example.first;
    }
}

TEST_F(MobeatzMusicBeatTest, TheOneNearestToThePedalsComesFirst) {
    train(bike);
    bike.setMotion(20, 58);
    tap(104);
    EXPECT_NEAR(52, music->cadence(), 0.5);
    bike.setMotion(20, 100);
    wait(3);
    EXPECT_NEAR(52, music->cadence(), 0.5) << "does not jump while the person speeds up";
    tap(128);
    tap(104);
    EXPECT_NEAR(104, music->cadence(), 0.5) << "another song in between";
}

TEST_F(MobeatzMusicBeatTest, TheChoiceCountsUntilTheBeatClearlyChanges) {
    train(bike);
    bike.setMotion(20, 95);
    tap(104);
    EXPECT_NEAR(104, music->cadence(), 0.5);
    music->chooseCadence(false);
    EXPECT_NEAR(52, music->cadence(), 0.5);
    tap(105.5);
    EXPECT_NEAR(52.75, music->cadence(), 0.5) << "nearly the same";
    tap(52);
    EXPECT_NEAR(52, music->cadence(), 0.5) << "the same, tapped half as fast";
    tap(110);
    EXPECT_NEAR(110, music->cadence(), 0.5) << "another song";
}

// ---- When the microphone runs

TEST_F(MobeatzMusicBeatTest, NothingRunsBeforeThePersonAsksForIt) {
    train(bike);
    music->setPageOpen(true);
    wait(3);
    EXPECT_EQ(0, phone->starts);
    phone->asks = true;
    music->useMicrophone();
    update();
    EXPECT_TRUE(music->asking());
    phone->now = SoundInput::Failed;
    phone->why = QStringLiteral("Nicht erlaubt.");
    update();
    EXPECT_FALSE(listens());
    EXPECT_FALSE(music->asking());
    EXPECT_EQ(QStringLiteral("Nicht erlaubt."), music->notice());
}

TEST_F(MobeatzMusicBeatTest, WithoutATrainingItRunsOnlyOnThePage) {
    music->setPageOpen(true);
    EXPECT_EQ(QString(), music->microphoneObstacle()) << "no bike needed";
    music->useMicrophone();
    EXPECT_FALSE(phone->inTraining);
    wait(3);
    EXPECT_TRUE(listens());
    music->setPageOpen(false);
    EXPECT_FALSE(listens());
    EXPECT_EQ(SoundInput::Off, phone->now);

    music->setPageOpen(true);
    music->useMicrophone();
    visible = false;
    wait(1);
    EXPECT_FALSE(listens()) << "another app is in front";
}

TEST_F(MobeatzMusicBeatTest, TheQuestionOfAndroidIsNotAnotherApp) {
    music->setPageOpen(true);
    phone->asks = true;
    music->useMicrophone();
    visible = false;
    wait(3);
    EXPECT_TRUE(music->asking());
    phone->now = SoundInput::On;
    visible = true;
    wait(1);
    EXPECT_TRUE(listens());
}

TEST_F(MobeatzMusicBeatTest, InATrainingOnABikeItGoesOnUntilTheEnd) {
    train(bike);
    music->setPageOpen(true);
    music->useMicrophone();
    EXPECT_TRUE(phone->inTraining);
    music->setPageOpen(false);
    visible = false;
    wait(5);
    EXPECT_TRUE(listens()) << "the music app is in front";
    pause();
    wait(60);
    EXPECT_TRUE(listens()) << "in a pause";
    music->trainingFinished();
    EXPECT_EQ(SoundInput::Off, phone->now);
    wait(1);
    EXPECT_FALSE(listens());
}

TEST_F(MobeatzMusicBeatTest, AForgottenPauseEndsIt) {
    train(bike);
    music->setPageOpen(true);
    music->useMicrophone();
    music->setPageOpen(false);
    pause();
    wait(MusicBeat::longestBreak + 2);
    EXPECT_EQ(SoundInput::Off, phone->now);
}

// The clock of the trainer runs from the connection on
TEST_F(MobeatzMusicBeatTest, AConnectedTrainerIsNoTraining) {
    trainer = &bike;
    bike.setMotion(0, 0);
    wait(3);
    ASSERT_TRUE(live->running());
    music->setPageOpen(true);
    for (Phone *source : {phone, phoneSound}) {
        source == phone ? music->useMicrophone() : music->usePhoneSound();
        EXPECT_FALSE(source->inTraining);
        wait(1);
        EXPECT_EQ(SoundInput::On, source->now);
        music->setPageOpen(false);
        EXPECT_EQ(SoundInput::Off, source->now) << "nobody has pedalled";
        music->setPageOpen(true);
    }
}

TEST_F(MobeatzMusicBeatTest, FiveMinutesWithoutPedallingEndItAlsoWithoutAPause) {
    for (StaticTrainer *device : {&crosstrainer, static_cast<StaticTrainer *>(&bike)}) {
        train(*device);
        Phone *source = device == &bike ? phone : phoneSound;
        source == phone ? music->useMicrophone() : music->usePhoneSound();
        device->setMotion(0, 0);
        wait(MusicBeat::longestBreak - 5);
        ASSERT_TRUE(live->running());
        EXPECT_EQ(SoundInput::On, source->now);
        wait(10);
        EXPECT_EQ(SoundInput::Off, source->now);
    }
}

TEST_F(MobeatzMusicBeatTest, ATrainingThatBeginsOnThePageTakesItAlong) {
    trainer = &bike;
    bike.setMotion(0, 0);
    wait(2);
    music->setPageOpen(true);
    music->useMicrophone();
    EXPECT_FALSE(phone->inTraining);
    train(bike);
    EXPECT_TRUE(phone->inTraining) << "Android has to know it before another app is in front";
    music->setPageOpen(false);
    visible = false;
    wait(5);
    EXPECT_TRUE(listens());
    EXPECT_EQ(2, phone->starts);
}

TEST_F(MobeatzMusicBeatTest, OnACrosstrainerThereIsOnlyTapping) {
    train(crosstrainer);
    music->setPageOpen(true);
    EXPECT_NE(QString(), music->microphoneObstacle());
    music->useMicrophone();
    EXPECT_EQ(0, phone->starts);
    tap(120);
    EXPECT_NEAR(120, music->bpm(), 0.5);
}

TEST_F(MobeatzMusicBeatTest, AHeadsetEndsItAndLeavesTapping) {
    train(bike);
    music->setPageOpen(true);
    music->useMicrophone();
    hear(TestMusic().play(TestMusic::Rock, 100, 6));
    music->setPageOpen(false);
    phone->trouble = QStringLiteral("Ein Kopfhörer ist verbunden.");
    wait(1);
    EXPECT_EQ(SoundInput::Off, phone->now);
    EXPECT_TRUE(qIsNaN(music->bpm())) << "the music in the headset is another one";
    EXPECT_TRUE(music->notice().contains(phone->trouble));
    phone->trouble.clear();
    wait(5);
    EXPECT_FALSE(listens()) << "nothing resumes it by itself";
    tap(90);
    EXPECT_NEAR(90, music->bpm(), 0.5);

    phone->trouble = QStringLiteral("Ein Kopfhörer ist verbunden.");
    music->setPageOpen(true);
    music->useMicrophone();
    EXPECT_EQ(1, phone->starts) << "not even tried with a headset";
}

TEST_F(MobeatzMusicBeatTest, SwitchedOffNothingOfItIsLeft) {
    train(bike);
    music->setPageOpen(true);
    music->useMicrophone();
    hear(TestMusic().play(TestMusic::Rock, 100, 6));
    switchOn(false);
    wait(1);
    EXPECT_FALSE(music->offered());
    EXPECT_EQ(SoundInput::Off, phone->now);
    EXPECT_TRUE(qIsNaN(music->bpm()));
    EXPECT_FALSE(live->metric(QStringLiteral("musicBeat"))->offered());
    music->useMicrophone();
    music->tap();
    EXPECT_EQ(1, phone->starts);
    EXPECT_EQ(0, music->taps());
}

// ---- The sound of the phone

TEST_F(MobeatzMusicBeatTest, ThePhoneListensToItselfOnEachDeviceAndWithAHeadset) {
    phone->trouble = QStringLiteral("Ein Kopfhörer ist verbunden.");
    for (StaticTrainer *device : {&crosstrainer, static_cast<StaticTrainer *>(&bike)}) {
        train(*device);
        music->setPageOpen(true);
        EXPECT_TRUE(music->phoneSoundOffered());
        music->usePhoneSound();
        EXPECT_EQ(MusicBeat::PhoneSound, music->source());
        EXPECT_TRUE(phoneSound->inTraining);
        hear(TestMusic().play(TestMusic::Rock, 128, 7), phoneSound);
        EXPECT_NEAR(128, music->bpm(), 1);
        EXPECT_EQ(QVector<int>{64}, cadences());
        music->useTaps();
        EXPECT_EQ(SoundInput::Off, phoneSound->now);
    }
    EXPECT_EQ(0, phone->starts) << "never with the microphone";
}

TEST_F(MobeatzMusicBeatTest, PausedMusicHasNoBeat) {
    train(crosstrainer);
    music->usePhoneSound();
    hear(TestMusic().play(TestMusic::Rock, 100, 7), phoneSound);
    EXPECT_NEAR(100, music->bpm(), 1);
    hear(TestMusic().silence(15), phoneSound);
    EXPECT_TRUE(qIsNaN(music->bpm()));
    EXPECT_EQ(MusicBeat::PhoneSound, music->source()) << "waits for the next song";
    hear(TestMusic().play(TestMusic::Rock, 90, 9), phoneSound);
    EXPECT_NEAR(90, music->bpm(), 1);
}

TEST_F(MobeatzMusicBeatTest, WhenAndroidRefusesTheSoundItSaysSoAndLeavesTapping) {
    music->setPageOpen(true);
    phoneSound->asks = true;
    music->usePhoneSound();
    EXPECT_TRUE(music->asking());
    phoneSound->now = SoundInput::Failed;
    phoneSound->why = QStringLiteral("Nicht erlaubt.");
    update();
    EXPECT_EQ(MusicBeat::Taps, music->source());
    EXPECT_EQ(QStringLiteral("Nicht erlaubt."), music->notice());
    EXPECT_EQ(0, phone->starts) << "the microphone is no silent replacement";
    tap(96);
    EXPECT_NEAR(96, music->bpm(), 0.5);
}

TEST_F(MobeatzMusicBeatTest, SaysWhyNothingArrivesAndListensOn) {
    music->setPageOpen(true);
    music->usePhoneSound();
    phoneSound->why = QStringLiteral("Gerade läuft keine Musik.");
    update();
    EXPECT_EQ(phoneSound->why, music->notice());
    EXPECT_EQ(MusicBeat::PhoneSound, music->source());
    phoneSound->why.clear();
    update();
    EXPECT_EQ(QString(), music->notice());
}

TEST_F(MobeatzMusicBeatTest, TheSoundOfThePhoneEndsLikeTheMicrophone) {
    music->setPageOpen(true);
    music->usePhoneSound();
    EXPECT_FALSE(phoneSound->inTraining);
    music->setPageOpen(false);
    EXPECT_EQ(SoundInput::Off, phoneSound->now) << "without a training only on the page";

    train(crosstrainer);
    music->setPageOpen(true);
    music->usePhoneSound();
    music->setPageOpen(false);
    visible = false;
    wait(5);
    EXPECT_EQ(SoundInput::On, phoneSound->now) << "the music app is in front";
    music->trainingFinished();
    EXPECT_EQ(SoundInput::Off, phoneSound->now);

    music->usePhoneSound();
    switchOn(false);
    wait(1);
    EXPECT_EQ(SoundInput::Off, phoneSound->now);
    music->usePhoneSound();
    EXPECT_EQ(SoundInput::Off, phoneSound->now);
}

TEST_F(MobeatzMusicBeatTest, OnlyOneSourceListensAtATime) {
    train(bike);
    music->setPageOpen(true);
    music->useMicrophone();
    hear(TestMusic().play(TestMusic::Rock, 100, 6));
    music->usePhoneSound();
    EXPECT_EQ(SoundInput::Off, phone->now);
    EXPECT_EQ(SoundInput::On, phoneSound->now);
    EXPECT_TRUE(qIsNaN(music->bpm())) << "it may be other music";
    music->useMicrophone();
    EXPECT_EQ(SoundInput::On, phone->now);
    EXPECT_EQ(SoundInput::Off, phoneSound->now);
}

// ---- For views that move with the music

TEST_F(MobeatzMusicBeatTest, KnowsWhereTheMusicIsBetweenTwoBeats) {
    EXPECT_TRUE(qIsNaN(music->phase()));
    tap(60, 5); // the clock is one beat after the last tap
    EXPECT_NEAR(0, std::remainder(music->phase(), 1), 0.01);
    now += 0.25;
    EXPECT_NEAR(0.25, music->phase(), 0.01);
    now += MusicBeat::timeTrue;
    EXPECT_TRUE(qIsNaN(music->phase())) << "too long ago to be true";
    EXPECT_NEAR(60, music->bpm(), 0.5);
}

TEST_F(MobeatzMusicBeatTest, SaysABeatOnceWhenTheTimerIsALittleEarly) {
    int beats = 0;
    QObject::connect(music, &MusicBeat::beat, [&beats] { beats++; });
    for (int i = 0; i < 5; i++) {
        now += 0.5;
        music->tap();
    }
    now += 0.4997; // the timer comes 0.3 ms before the beat
    QTest::qWait(800);
    EXPECT_EQ(1, beats);
}

TEST_F(MobeatzMusicBeatTest, SaysEachBeat) {
    music->setClock(&MusicBeat::clock);
    QVector<double> beats;
    QObject::connect(music, &MusicBeat::beat, [&beats] { beats.append(MusicBeat::clock()); });
    double last = 0;
    for (int i = 0; i < 5; i++) {
        last = MusicBeat::clock();
        music->tap();
        QTest::qWait(300);
    }
    beats.clear();
    QTest::qWait(1300);
    ASSERT_GE(beats.size(), 3);
    ASSERT_LE(beats.size(), 5);
    const double period = 60 / music->bpm();
    for (const double beat : beats)
        EXPECT_NEAR(0, std::remainder(beat - last, period), 0.06);
}
