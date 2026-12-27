#include "beattracker.h"
#include "testsongs.h"

#include <cstdio>
#include <functional>
#include <gtest/gtest.h>

// All sounds are made up, see testmusic.h. The limits are what the beat has to be good for: at 1 % the feet are off by
// less than one turn a minute.

namespace {

constexpr double clockOffset = 5000; // the clock of a phone has been running for a while

/** Gives the sound to the tracker as a microphone does, and watches. */
class Listener {
  public:
    BeatTracker tracker;
    double highestConfidence = 0;

    /** From one second of the sound to another, without an end: all of it. */
    void hear(const TestMusic &music, double from = 0, double to = 1e9) {
        const int piece = TestMusic::rate / 10;
        for (size_t i = size_t(from * TestMusic::rate); i + piece <= music.samples.size() && i < to * TestMusic::rate; i += piece) {
            tracker.add(music.samples.data() + i, piece, TestMusic::rate, clockOffset + i / double(TestMusic::rate));
            highestConfidence = std::max(highestConfidence, tracker.beat().confidence);
        }
    }
    /** How far the result is from the beat, in parts of it. Counted twice as fast or half as fast is the same music. */
    double error(double bpm) const {
        double ratio = tracker.beat().bpm / bpm;
        while (ratio > 1.42)
            ratio /= 2;
        while (ratio < 0.71)
            ratio *= 2;
        return std::abs(ratio - 1);
    }
    bool sureOf(double bpm) const { return tracker.beat().confidence >= BeatTracker::sure && error(bpm) <= 0.01; }
    /** From the time of the result to the nearest beat of the music in s. */
    double distanceToBeat(const TestMusic &music) const {
        double distance = 1e9;
        for (const double beat : music.beats)
            distance = std::min(distance, std::abs(clockOffset + beat - tracker.beat().time));
        return distance;
    }
};

const char *const names[] = {"four on the floor", "rock", "ballad", "hardstyle"};

/** Each kind of music at some beats, changed by the test. All have to be found within the time. */
void expectAllFound(const char *what, double seconds, std::function<void(TestMusic &)> change, int styles = 4) {
    double worst = 0, lowest = 1;
    for (int style = 0; style < styles; style++) {
        for (const double bpm : {62.0, 90.0, 128.0, 174.0}) {
            TestMusic music(unsigned(bpm) + unsigned(style));
            music.play(TestMusic::Style(style), bpm, seconds);
            change(music);
            Listener listener;
            listener.hear(music);
            EXPECT_TRUE(listener.sureOf(bpm)) << what << ", " << names[style] << " at " << bpm << ": " << listener.tracker.beat().bpm
                                              << ", confidence " << listener.tracker.beat().confidence;
            worst = std::max(worst, listener.error(bpm));
            lowest = std::min(lowest, listener.tracker.beat().confidence);
        }
    }
    std::printf("beat of %s after %.0f s: error up to %.2f %%, confidence from %.2f\n", what, seconds, worst * 100, lowest);
}

} // namespace

TEST(MobeatzBeatTrackerTest, FindsTheBeatOfClearMusicWithinSixSeconds) {
    expectAllFound("clear music", 6, [](TestMusic &) {});
}

TEST(MobeatzBeatTrackerTest, FindsItInTheEchoOfAHall) {
    expectAllFound("music in a hall", 11, [](TestMusic &music) { music.throughRoom().addNoise(0.005f); });
}

TEST(MobeatzBeatTrackerTest, FindsItInNoiseAsLoudAsTheMusic) {
    // The quiet ballad is lost there, see below
    expectAllFound("music in noise", 8, [](TestMusic &music) { music.addNoise(music.loudness()); }, 2);
}

TEST(MobeatzBeatTrackerTest, FindsItWhileSomebodyTalks) {
    expectAllFound("music and speech", 12, [](TestMusic &music) { music.addSpeech(0.1f); }, 2);
}

TEST(MobeatzBeatTrackerTest, IsNotSureWhenTheMusicIsLost) {
    for (const double bpm : {62.0, 90.0, 128.0}) {
        TestMusic music(7);
        music.play(TestMusic::Ballad, bpm, 12).addNoise(0.2f); // about 12 dB louder
        Listener listener;
        listener.hear(music);
        EXPECT_LT(listener.highestConfidence, BeatTracker::sure) << bpm;
    }
}

TEST(MobeatzBeatTrackerTest, SpeechAndNoiseHaveNoBeat) {
    double highest = 0;
    for (unsigned i = 0; i < 6; i++) {
        TestMusic sound(50 + i);
        sound.silence(20);
        i % 3 == 0 ? sound.addNoise(0.05f) : sound.addSpeech(0.2f);
        if (i % 3 == 2)
            sound.throughRoom();
        Listener listener;
        listener.hear(sound);
        highest = std::max(highest, listener.highestConfidence);
    }
    std::printf("confidence in speech and noise: at most %.2f\n", highest);
    EXPECT_LT(highest, BeatTracker::sure);
}

TEST(MobeatzBeatTrackerTest, TheBeatOfASongDoesNotStayWhenSomebodyTalksAfterIt) {
    double longest = 0;
    for (const int style : {TestMusic::Rock, TestMusic::Ballad}) {
        for (const double bpm : {95.0, 128.0}) {
            TestMusic music, speech{unsigned(style + bpm)};
            music.play(TestMusic::Style(style), bpm, 14);
            speech.silence(22).addSpeech(0.2f);
            music.samples.insert(music.samples.end(), speech.samples.begin(), speech.samples.end());
            Listener listener;
            listener.hear(music, 0, 14);
            ASSERT_TRUE(listener.sureOf(bpm));
            for (double after = 0; after < 21; after += 0.5) {
                listener.hear(music, 14 + after, 14.5 + after);
                if (listener.tracker.beat().confidence >= BeatTracker::sure)
                    longest = std::max(longest, after + 0.5);
            }
        }
    }
    std::printf("speech after a song: its beat stays for up to %.1f s\n", longest);
    EXPECT_LE(longest, 10);
}

// Half time drums and strokes between the beats fit the half or double count nearly as well
TEST(MobeatzBeatTrackerTest, StaysWithOneCountAndOnTheBeatWhileTheDrumsPlay) {
    for (const TestSong &song : TestSong::all()) {
        for (const double bpm : {88.0, 128.0}) {
            TestMusic music;
            music.bars(int(26 * bpm / 60 / 4), bpm, song.drums);
            Listener listener;
            listener.hear(music, 0, 10);
            ASSERT_TRUE(listener.sureOf(bpm)) << song.name << " at " << bpm << ": " << listener.tracker.beat().bpm << ", confidence "
                                              << listener.tracker.beat().confidence;
            const MusicalBeat first = listener.tracker.beat();
            MusicalBeat last = first;
            int jumps = 0;
            for (double time = 10; time < music.seconds() - 0.5; time += 0.5) {
                listener.hear(music, time, time + 0.5);
                const MusicalBeat beat = listener.tracker.beat();
                ASSERT_GE(beat.confidence, BeatTracker::sure) << song.name << " at " << bpm << " after " << time << " s";
                ASSERT_NEAR(first.bpm, beat.bpm, first.bpm * 0.02) << song.name << " at " << bpm << " after " << time << " s";
                jumps += std::abs(std::remainder(beat.time - last.time, 60 / beat.bpm)) > 0.1;
                last = beat;
            }
            EXPECT_LE(jumps, 1) << song.name << " at " << bpm;
        }
    }
}

TEST(MobeatzBeatTrackerTest, FollowsTheNextSong) {
    for (const double next : {140.0, 97.0}) {
        TestMusic music;
        music.play(TestMusic::Rock, 120, 12).play(TestMusic::FourOnTheFloor, next, 12);
        Listener listener;
        listener.hear(music, 0, 12);
        EXPECT_TRUE(listener.sureOf(120));
        double after = 0;
        while (after < 12 && !listener.sureOf(next)) {
            listener.hear(music, 12 + after, 12.5 + after);
            after += 0.5;
        }
        std::printf("from 120 to %.0f: after %.1f s\n", next, after);
        EXPECT_LE(after, 9);
    }
}

TEST(MobeatzBeatTrackerTest, SilenceHasNoBeatAndTheMusicAfterItHasOneAgain) {
    TestMusic music;
    music.silence(4).play(TestMusic::Rock, 110, 8).silence(5).play(TestMusic::Rock, 86, 7);
    Listener listener;
    listener.hear(music, 0, 4);
    EXPECT_TRUE(std::isnan(listener.tracker.beat().bpm));
    EXPECT_EQ(0, listener.tracker.beat().confidence);
    listener.hear(music, 4, 12);
    EXPECT_TRUE(listener.sureOf(110));
    listener.hear(music, 12, 17);
    EXPECT_TRUE(std::isnan(listener.tracker.beat().bpm)) << "after a few silent seconds";
    listener.hear(music, 17);
    EXPECT_TRUE(listener.sureOf(86)) << listener.tracker.beat().bpm << " " << listener.tracker.beat().confidence;
}

TEST(MobeatzBeatTrackerTest, TellsWhenTheBeatWas) {
    double worst = 0;
    for (int style = 0; style < 4; style++) {
        for (const double bpm : {90.0, 104.3, 128.0}) {
            TestMusic music;
            music.play(TestMusic::Style(style), bpm, 9);
            Listener listener;
            listener.hear(music);
            const double age = clockOffset + music.seconds() - listener.tracker.beat().time;
            EXPECT_TRUE(age >= 0 && age < 1.5) << age;
            // Only where each beat was found, not each second one, there is one to compare with
            ASSERT_LT(listener.tracker.beat().bpm, bpm * 1.1);
            worst = std::max(worst, listener.distanceToBeat(music));
        }
    }
    std::printf("time of the beat: off by up to %.0f ms\n", worst * 1000);
    EXPECT_LT(worst, 0.03);
}

TEST(MobeatzBeatTrackerTest, TheVolumeDoesNotMatter) {
    for (const float volume : {0.01f, 0.9f}) {
        TestMusic music;
        music.play(TestMusic::Rock, 98, 7, volume);
        Listener listener;
        listener.hear(music);
        EXPECT_TRUE(listener.sureOf(98)) << volume;
    }
}

// Android gives 1024 samples whatever the rate is, and some USB headphones want 96000 a second
TEST(MobeatzBeatTrackerTest, FindsItInPiecesOfAFastOutput) {
    TestMusic music;
    music.play(TestMusic::Rock, 120, 9);
    Listener listener;
    for (double time = 0; time < music.seconds() - 0.03; time += 0.04) {
        std::vector<float> piece(1024);
        for (int i = 0; i < 1024; i++)
            piece[i] = music.samples[size_t(time * TestMusic::rate) + i / 2];
        listener.tracker.add(piece.data(), 1024, 2 * TestMusic::rate, clockOffset + time);
    }
    EXPECT_TRUE(listener.sureOf(120)) << listener.tracker.beat().bpm << " " << listener.tracker.beat().confidence;
}

// The volume of a loudspeaker is already in the sound of the phone, and 8 bit leave little of quiet music
TEST(MobeatzBeatTrackerTest, FindsItInShortPiecesOfQuietMusic) {
    for (const double volume : {0.1, 0.05, 0.03, 0.02}) {
        TestMusic music;
        music.play(TestMusic::Rock, 120, 13, float(volume));
        Listener listener;
        for (double time = 0; time < music.seconds() - 0.03; time += 0.04) {
            std::vector<float> piece(1024);
            for (int i = 0; i < 1024; i++)
                piece[i] = std::round(music.samples[size_t(time * TestMusic::rate) + i] * 128) / 128;
            listener.tracker.add(piece.data(), 1024, TestMusic::rate, clockOffset + time);
        }
        std::printf("volume %.2f: confidence %.2f\n", volume, listener.tracker.beat().confidence);
        EXPECT_TRUE(listener.sureOf(120)) << volume << ": " << listener.tracker.beat().bpm;
    }
}

// The sound of the phone comes like this: 1024 samples of 8 bit, at most 20 times a second and never quite on time
TEST(MobeatzBeatTrackerTest, FindsItInShortPiecesWithGaps) {
    double worst = 0;
    for (int style = 0; style < 4; style++) {
        for (const double bpm : {75.0, 100.0, 128.0, 174.0}) {
            TestMusic music(3);
            music.play(TestMusic::Style(style), bpm, 13);
            std::mt19937 random(5);
            std::uniform_real_distribution<double> late(0, 0.012);
            Listener listener;
            for (double time = 0; time < music.seconds() - 0.03; time += 0.05 + late(random)) {
                if (time > 5 && time < 5.4)
                    continue; // the phone was busy
                std::vector<float> piece(1024);
                for (int i = 0; i < 1024; i++)
                    piece[i] = std::round(music.samples[size_t(time * TestMusic::rate) + i] * 127) / 127;
                listener.tracker.add(piece.data(), 1024, TestMusic::rate, clockOffset + time);
            }
            EXPECT_TRUE(listener.sureOf(bpm)) << names[style] << " at " << bpm << ": " << listener.tracker.beat().bpm
                                              << ", confidence " << listener.tracker.beat().confidence;
            worst = std::max(worst, listener.error(bpm));
        }
    }
    std::printf("beat of short pieces with gaps: error up to %.2f %%\n", worst * 100);
}
