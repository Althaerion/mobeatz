package org.cagnulen.qdomyoszwift;

import android.content.Context;
import android.media.AudioManager;
import android.media.audiofx.Visualizer;
import java.util.ArrayDeque;
import java.util.Arrays;

/**
 * What the phone plays, for the beat of the music (Musiktakt), called by src/mobeatz/androidsoundinput.cpp on the Qt
 * thread.
 *
 * The Visualizer of Android gives short pieces of the output, whatever app plays and wherever it goes. It only looks: no
 * audio focus, no microphone, no mode of a call, so a headset keeps its full sound. Android wants the permission
 * RECORD_AUDIO for it all the same, and MODIFY_AUDIO_SETTINGS for the output of all apps (session 0). A service of the
 * type microphone is not needed. The sound is only in memory and never stored or sent.
 *
 * Only the wave counts: the level the Visualizer can measure stays at its last value when the music is paused.
 */
public class PhoneSound {
    private static final String TAG = "PhoneSound";
    private static final long SECOND = 1_000_000_000L; // ns
    private static final long EVERY_MS = 40; // a piece lasts about 21 ms. The beat needs at least 9 a second
    private static final long GIVE_UP_AFTER = 10 * SECOND;

    // trouble()
    static final int NOTHING_PLAYS = 1;
    static final int ONLY_SILENCE = 2;

    static class Piece {
        short[] samples;
        int rate;
        long time; // of the first sample, in ns on the clock of System.nanoTime()
    }

    /** From the thread that asks Android to the one of the beat. Knows what is sound and what is silence. */
    static class Pieces {
        static final int MOST = 128; // about 5 s, the app may be busy for a moment
        private static final long REPEATED_IS_SILENCE = 300_000_000L;
        private static final long SILENT_AFTER = 5 * SECOND;

        private final ArrayDeque<Piece> pieces = new ArrayDeque<>();
        private byte[] last;
        private long changed; // when the wave was not the last one again
        private long heard;   // when there was a sound

        Pieces(long now) {
            changed = heard = now;
        }

        /** @param wave as the Visualizer gives it: unsigned, 128 is the middle. It ends at the time now. */
        synchronized void add(byte[] wave, int rate, long now) {
            boolean silent = swing(wave) <= 1; // also when the middle is a little off
            if (Arrays.equals(wave, last)) {
                // Nothing was played since. For a moment that is usual, then the music is paused
                if (!silent && now - changed < REPEATED_IS_SILENCE)
                    return;
                silent = true;
            } else {
                last = wave.clone();
                changed = now;
            }
            if (!silent)
                heard = now;
            Piece piece = new Piece();
            piece.samples = new short[wave.length];
            for (int i = 0; !silent && i < wave.length; i++)
                piece.samples[i] = (short) (((wave[i] & 0xFF) - 128) * 256);
            piece.rate = rate;
            piece.time = now - wave.length * SECOND / rate;
            if (pieces.size() == MOST)
                pieces.removeFirst();
            pieces.addLast(piece);
        }

        /** The oldest one, null without any. */
        synchronized Piece next() {
            return pieces.pollFirst();
        }

        /** Why there is no sound, 0 if there is. */
        synchronized int trouble(long now, boolean musicPlays) {
            return now - heard < SILENT_AFTER ? 0 : musicPlays ? ONLY_SILENCE : NOTHING_PLAYS;
        }

        private static int swing(byte[] wave) {
            int low = 255, high = 0;
            for (byte value : wave) {
                low = Math.min(low, value & 0xFF);
                high = Math.max(high, value & 0xFF);
            }
            return high - low;
        }
    }

    /** Asks Android again and again until it is told to end or Android refuses for some time. */
    private static class Listener extends Thread {
        final Pieces pieces = new Pieces(System.nanoTime());
        private Visualizer visualizer = open();
        private volatile boolean ended;

        Listener() {
            super(TAG);
        }

        void end() {
            ended = true;
            interrupt();
            try {
                join(500); // so that the next one does not meet it
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }

        @Override
        public void run() {
            long worked = System.nanoTime();
            while (!ended) {
                boolean works = false;
                try {
                    if (visualizer == null)
                        visualizer = open();
                    byte[] wave = new byte[visualizer.getCaptureSize()];
                    works = visualizer.getWaveForm(wave) == Visualizer.SUCCESS;
                    if (works) {
                        worked = System.nanoTime();
                        pieces.add(wave, visualizer.getSamplingRate() / 1000, worked); // Android gives mHz
                    }
                } catch (RuntimeException e) {
                    QLog.e(TAG, "no sound", e);
                    works = false;
                }
                if (!works) { // the output has changed, or another app has taken it
                    release();
                    if (System.nanoTime() - worked > GIVE_UP_AFTER)
                        break;
                }
                try {
                    Thread.sleep(works ? EVERY_MS : 1000);
                } catch (InterruptedException e) {
                    break;
                }
            }
            release();
            QLog.d(TAG, "has ended");
        }

        private void release() {
            if (visualizer != null)
                visualizer.release();
            visualizer = null;
        }

        private static Visualizer open() {
            Visualizer visualizer = new Visualizer(0); // the output of all apps
            try {
                visualizer.setEnabled(false); // another app may have left it on, then nothing can be set
                visualizer.setCaptureSize(Visualizer.getCaptureSizeRange()[1]);
                // The other mode makes each moment equally loud, that would remove the beat
                visualizer.setScalingMode(Visualizer.SCALING_MODE_AS_PLAYED);
                if (visualizer.setEnabled(true) != Visualizer.SUCCESS)
                    throw new IllegalStateException("not enabled");
                return visualizer;
            } catch (RuntimeException e) {
                visualizer.release();
                throw e;
            }
        }
    }

    private static Listener listener;
    private static int rate;
    /** Time of the first sample of the last read(), in ns on the clock of System.nanoTime(). */
    static long firstSample;

    /** The permission is there. False if Android refuses the sound. */
    public static synchronized boolean start(Context context, boolean inTraining) {
        stop(context);
        try {
            listener = new Listener();
            listener.start();
            QLog.d(TAG, "listens, in training: " + inTraining);
            return true;
        } catch (RuntimeException e) { // also without the permission
            QLog.e(TAG, "not started", e);
            listener = null;
            return false;
        }
    }

    public static synchronized void stop(Context context) {
        if (listener != null)
            listener.end();
        listener = null;
    }

    public static synchronized boolean running() {
        return listener != null && listener.isAlive();
    }

    /** The next piece, null for nothing. Its time is in firstSample. */
    public static synchronized short[] read() {
        Piece piece = listener == null ? null : listener.pieces.next();
        if (piece == null)
            return null;
        firstSample = piece.time;
        rate = piece.rate;
        return piece.samples;
    }

    /** Of the last read(), samples per second. */
    public static int rate() {
        return rate;
    }

    /** Why nothing is heard: NOTHING_PLAYS, ONLY_SILENCE or 0. */
    public static synchronized int trouble(Context context) {
        AudioManager manager = (AudioManager) context.getSystemService(Context.AUDIO_SERVICE);
        return listener == null ? 0 : listener.pieces.trouble(System.nanoTime(), manager.isMusicActive());
    }
}
