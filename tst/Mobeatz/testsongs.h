#ifndef MOBEATZ_TESTSONGS_H
#define MOBEATZ_TESTSONGS_H

#include "testmusic.h"

/** Made up songs of about a minute, with what makes the beat hard to count or to hear. */
struct TestSong {
    using Bar = TestMusic::Bar;

    const char *name;
    Bar drums;
    Bar pause; ///< the break in the middle, 8 bars
    Bar after;

    TestMusic play(double bpm, unsigned seed = 1) const {
        TestMusic music(seed);
        const int bars = int(24 * bpm / 60 / 4); // 24 s
        return music.bars(bars, bpm, drums).bars(8, bpm, pause).bars(bars, bpm, after);
    }

    static const std::vector<TestSong> &all() {
        static const char *four = "9000900090009000", *back = "0000900000009000", *sixteenths = "5353535353535353";
        static const Bar chords{nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 1, 0.15f};
        static const Bar figure{nullptr, nullptr, nullptr, nullptr, nullptr, "9000009000900000", 1, 0.2f};
        static const Bar house{four, back, nullptr, "0090009000900090", nullptr, nullptr, 0.6f};
        static const Bar disco{four, back, sixteenths, "0070007000700070", "9090909090909090", "9009009090090090", 0.6f};
        static const Bar trap{"9000000000900000", "0000000090000000", "6060606060606666", nullptr, "9000000000900000", "5000005000500000", 0.5f};
        static const Bar breakbeat{"9000000000900000", back, "6060606060606060", nullptr, "9000009000900090", nullptr, 0.4f};
        static const Bar dembow{four, "0009009000090090", "3030303030303030", nullptr, "9000009000009000", "0050000050000050", 0.5f};
        static const Bar rock{"9000000090900000", back, "6040604060406040", nullptr, "9000900090009000", nullptr, 0.6f, 0.2f};
        static const std::vector<TestSong> songs{{"house, hats off the beat", house, figure, disco},
                                                 {"half time drums", trap, figure, trap},
                                                 {"drum and bass", breakbeat, chords, breakbeat},
                                                 {"dembow", dembow, figure, dembow},
                                                 {"disco, sixteenths", disco, chords, disco},
                                                 {"rock, quiet break", rock, chords, rock}};
        return songs;
    }
};

#endif // MOBEATZ_TESTSONGS_H
