package org.cagnulen.qdomyoszwift;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;

import java.util.Arrays;
import org.junit.Test;

public class PhoneSoundTest {
    private static final long MS = 1_000_000L, SECOND = 1000 * MS;
    private static final int RATE = 48000;

    private final PhoneSound.Pieces pieces = new PhoneSound.Pieces(0);

    /** Android gives unsigned bytes, 128 is the middle. */
    private static byte[] wave(int... values) {
        byte[] wave = new byte[values.length];
        for (int i = 0; i < values.length; i++)
            wave[i] = (byte) values[i];
        return wave;
    }

    private short[] nextSamples() {
        PhoneSound.Piece piece = pieces.next();
        return piece == null ? null : piece.samples;
    }

    @Test
    public void theWaveBecomesSamplesAroundZero() {
        pieces.add(wave(128, 255, 0, 192), RATE, SECOND);
        assertArrayEquals(new short[] {0, 127 * 256, -32768, 64 * 256}, nextSamples());
        assertNull(pieces.next());
    }

    @Test
    public void theTimeIsTheOneOfTheFirstSample() {
        byte[] wave = new byte[1024];
        wave[0] = 50;
        pieces.add(wave, RATE, 2 * SECOND); // ends now, 1024 samples of 48000 a second are 21.3 ms
        assertEquals(1_978_666_667L, pieces.next().time, 1);
    }

    @Test
    public void aWaveWithoutSwingIsSilence() {
        for (int level : new int[] {128, 127, 0}) { // 0 would be the loudest sample there is
            pieces.add(wave(level, level, level), RATE, SECOND);
            assertArrayEquals("level " + level, new short[3], nextSamples());
        }
        pieces.add(wave(128, 127, 128), RATE, SECOND); // rounding
        assertArrayEquals(new short[3], nextSamples());
    }

    @Test
    public void whenTheMusicIsPausedAndroidRepeatsTheLastWaveAndThatIsSilence() {
        pieces.add(wave(100, 150, 90), RATE, SECOND);
        pieces.next();
        // For a moment it may only be that nothing new was played yet: neither sound nor silence
        pieces.add(wave(100, 150, 90), RATE, SECOND + 40 * MS);
        assertNull(pieces.next());
        pieces.add(wave(100, 150, 90), RATE, SECOND + 400 * MS);
        assertArrayEquals(new short[3], nextSamples());
        pieces.add(wave(100, 150, 90), RATE, 100 * SECOND);
        assertArrayEquals(new short[3], nextSamples());

        pieces.add(wave(90, 100, 150), RATE, 101 * SECOND);
        assertArrayEquals(new short[] {-38 * 256, -28 * 256, 22 * 256}, nextSamples());
    }

    @Test
    public void whatNobodyFetchesIsDroppedAfterSomeSeconds() {
        for (int i = 0; i < 10_000; i++)
            pieces.add(wave(100, 150, i % 50), RATE, i * 40 * MS);
        int count = 0;
        PhoneSound.Piece first = pieces.next();
        for (PhoneSound.Piece piece = first; piece != null; piece = pieces.next())
            count++;
        assertEquals(PhoneSound.Pieces.MOST, count);
        assertEquals((10_000 - count) * 40 * MS, first.time, MS);
    }

    @Test
    public void saysWhyNothingIsHeard() {
        assertEquals(0, pieces.trouble(SECOND, false)); // just started
        assertEquals(PhoneSound.NOTHING_PLAYS, pieces.trouble(6 * SECOND, false));
        assertEquals(PhoneSound.ONLY_SILENCE, pieces.trouble(6 * SECOND, true));
        pieces.add(wave(100, 150, 90), RATE, 7 * SECOND);
        assertEquals(0, pieces.trouble(8 * SECOND, true));
        for (int i = 0; i < 200; i++)
            pieces.add(wave(128, 128, 128), RATE, 7 * SECOND + i * 40 * MS);
        assertEquals(PhoneSound.ONLY_SILENCE, pieces.trouble(15 * SECOND, true));
    }
}
