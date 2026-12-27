#include "tappedbeat.h"

#include <cmath>
#include <gtest/gtest.h>
#include <random>

TEST(MobeatzTappedBeatTest, FourTapsAreABeat) {
    TappedBeat taps;
    for (const double time : {10.0, 10.5, 11.0}) {
        taps.tap(time);
        EXPECT_TRUE(std::isnan(taps.beat().bpm));
    }
    taps.tap(11.5);
    EXPECT_NEAR(120, taps.beat().bpm, 0.01);
    EXPECT_NEAR(11.5, taps.beat().time, 0.001);
    EXPECT_GT(taps.beat().confidence, 0.99);
}

TEST(MobeatzTappedBeatTest, AnUnsteadyHandStillFindsIt) {
    std::mt19937 random(1);
    std::normal_distribution<double> error(0, 0.025);
    for (const double bpm : {60.0, 95.0, 150.0}) {
        TappedBeat taps;
        for (int i = 0; i < 12; i++)
            taps.tap(100 + i * 60 / bpm + error(random));
        EXPECT_NEAR(bpm, taps.beat().bpm, bpm * 0.015);
        EXPECT_GE(taps.beat().confidence, BeatTracker::sure);
    }
}

TEST(MobeatzTappedBeatTest, AfterAPauseOrWithAnotherBeatANewRowBegins) {
    TappedBeat taps;
    for (int i = 0; i < 8; i++)
        taps.tap(i * 0.5);
    taps.tap(20); // the next song
    EXPECT_EQ(1, taps.count());
    EXPECT_NEAR(120, taps.beat().bpm, 0.01) << "until the new one is known";
    for (int i = 1; i < 4; i++)
        taps.tap(20 + i * 0.75);
    EXPECT_NEAR(80, taps.beat().bpm, 0.01);
    for (int i = 1; i < 4; i++) // without a pause
        taps.tap(22.25 + i * 0.4);
    EXPECT_NEAR(150, taps.beat().bpm, 0.01);
}

TEST(MobeatzTappedBeatTest, ABouncingFingerIsOneTap) {
    TappedBeat taps;
    for (int i = 0; i < 5; i++) {
        taps.tap(i * 0.6);
        taps.tap(i * 0.6 + 0.05);
    }
    EXPECT_EQ(5, taps.count());
    EXPECT_NEAR(100, taps.beat().bpm, 0.01);
}
