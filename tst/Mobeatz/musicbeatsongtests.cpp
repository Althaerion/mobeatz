#include "Tools/testsettings.h"
#include "livestate.h"
#include "statictrainer.h"
#include "testsongs.h"

#include <cstdio>
#include <gtest/gtest.h>

// What a person on a crosstrainer sees over whole songs. All of them are made up, see testsongs.h.

namespace {

struct Heard : SoundInput {
    State now = Off;
    QVector<SoundPiece> pieces;
    QString obstacle() const override { return QString(); }
    void start(bool) override { now = On; }
    void stop() override { now = Off; }
    State state() override { return now; }
    QString problem() const override { return QString(); }
    QVector<SoundPiece> read() override {
        QVector<SoundPiece> all;
        all.swap(pieces);
        return all;
    }
};

struct Share {
    int looks = 0, shown = 0, otherCount = 0, otherBeat = 0;
    double hidden = 0, longestHidden = 0;
};

class MobeatzMusicBeatSongTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzMusicBeatSong")};

    MobeatzMusicBeatSongTest() {
        settings.qsettings.clear();
        settings.activate();
        settings.qsettings.setValue(QStringLiteral("mobeatz/functions/musicBeat"), true);
    }

    /** The sound of the phone: 1024 samples of 8 bit, some 22 times a second, never quite on time and with some stalls. */
    static QVector<SoundPiece> asPhone(const TestMusic &music) {
        QVector<SoundPiece> pieces;
        std::mt19937 random(5);
        std::uniform_real_distribution<double> late(0, 0.012), any(0, 1);
        for (double time = 0; time < music.seconds() - 0.03; time += 0.04 + late(random) + (any(random) < 0.004 ? 0.35 : 0)) {
            std::vector<float> piece(1024);
            for (int i = 0; i < 1024; i++)
                piece[i] = std::round(std::min(0.99f, std::max(-1.0f, music.samples[size_t(time * TestMusic::rate) + i])) * 128) / 128;
            pieces.append({piece, double(TestMusic::rate), time + late(random) / 4});
        }
        return pieces;
    }
    static QVector<SoundPiece> asMicrophone(const TestMusic &music) {
        QVector<SoundPiece> pieces;
        const int size = TestMusic::rate / 10;
        for (size_t i = 0; i + size <= music.samples.size(); i += size)
            pieces.append({std::vector<float>(music.samples.begin() + long(i), music.samples.begin() + long(i) + size),
                           double(TestMusic::rate), double(i) / TestMusic::rate});
        return pieces;
    }

    /** Somebody pedals with the beat. The first ten seconds do not count. */
    static void hear(const QVector<SoundPiece> &pieces, double bpm, Share &share) {
        StaticTrainer crosstrainer(150, 130, bpm, 20);
        LiveState live;
        auto *heard = new Heard;
        double now = 1000;
        live.musicBeat()->setPhoneSound(heard);
        live.musicBeat()->setClock([&now] { return now; });
        live.update(&crosstrainer);
        live.musicBeat()->update(live, &crosstrainer);
        live.musicBeat()->setPageOpen(true);
        live.musicBeat()->usePhoneSound();
        double next = 0.2, hidden = 0;
        for (const SoundPiece &piece : pieces) {
            heard->pieces.append({piece.samples, piece.rate, 1000 + piece.time});
            if (piece.time < next)
                continue;
            next += 0.2;
            now = 1000 + piece.time + 0.03;
            crosstrainer.setSeconds(int(piece.time) + 1);
            live.update(&crosstrainer);
            live.musicBeat()->update(live, &crosstrainer);
            if (piece.time < 10)
                continue;
            const double shown = live.musicBeat()->bpm();
            share.looks++;
            if (qIsNaN(shown)) {
                hidden += 0.2;
                share.hidden += 0.2;
                share.longestHidden = std::max(share.longestHidden, hidden);
                continue;
            }
            hidden = 0;
            share.shown++;
            const double octaves = std::log2(shown / bpm);
            if (std::abs(octaves - std::round(octaves)) > 0.03)
                share.otherBeat++;
            else if (std::abs(octaves) > 0.5)
                share.otherCount++;
        }
    }
    static double percent(int part, int all) { return 100.0 * part / std::max(1, all); }
    static void print(const char *name, const Share &share) {
        std::printf("%-26s shown %5.1f %%, longest without %4.1f s, twice or half %5.1f %%, wrong %4.1f %%\n", name,
                    percent(share.shown, share.looks), share.longestHidden, percent(share.otherCount, share.shown),
                    percent(share.otherBeat, share.shown));
    }
};

} // namespace

TEST_F(MobeatzMusicBeatSongTest, ShowsTheBeatThatIsPedalledAllTheTime) {
    for (const TestSong &song : TestSong::all()) {
        Share share;
        for (const double bpm : {88.0, 128.0, 140.0})
            hear(asPhone(song.play(bpm)), bpm, share);
        print(song.name, share);
        EXPECT_EQ(0, share.otherBeat) << song.name;
        EXPECT_EQ(0, share.otherCount) << song.name;
        EXPECT_GE(percent(share.shown, share.looks), 99) << song.name;
    }
}

TEST_F(MobeatzMusicBeatSongTest, AlsoWithTheMicrophoneInAHall) {
    for (const TestSong &song : TestSong::all()) {
        Share share;
        hear(asMicrophone(song.play(132).throughRoom().addNoise(0.005f)), 132, share);
        print(song.name, share);
        EXPECT_EQ(0, share.otherBeat) << song.name;
        EXPECT_EQ(0, share.otherCount) << song.name;
        EXPECT_GE(percent(share.shown, share.looks), 90) << song.name;
    }
}
