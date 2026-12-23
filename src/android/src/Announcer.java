package org.cagnulen.qdomyoszwift;

import android.content.Context;
import android.content.res.AssetFileDescriptor;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaPlayer;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.speech.tts.TextToSpeech;
import android.speech.tts.UtteranceProgressListener;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * The announcements of Mobeatz over the music of another app, called by src/mobeatz/androidannouncer.cpp. The music is
 * quieter from the first word to the last one. Everything runs on one thread of its own, so there is never more than
 * one announcement and nobody waits for it.
 */
public class Announcer {
    private static final String TAG = "MobeatzAnnouncer";
    private static final String FOLDER = "mobeatz/ansagen/";
    /** No announcement is that long: whatever hangs then gives the music back. */
    private static final long LONGEST_MS = 15000;
    /** The voice of Android may start slowly the first time. Later than that a sentence is no longer true. */
    private static final long LATEST_START_MS = 4000;

    private static Announcer instance;

    private final Handler handler;
    private final Context context;
    private final AudioManager audio;
    private final AudioAttributes attributes = new AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_ASSISTANCE_NAVIGATION_GUIDANCE)
            .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH)
            .build();
    private final AudioManager.OnAudioFocusChangeListener focusListener;
    private final Runnable timeout = this::finish;
    private final List<MediaPlayer> players = new ArrayList<>();
    private AudioFocusRequest focusRequest; // from Android 8 on
    private boolean focused;
    private boolean focusedLow; // with lowMusic
    private float volume = 1; // of the voice, 0 to 1
    private boolean lowMusic; // a quiet voice needs music that is much quieter
    private int current; // number of the announcement, callbacks of an older one do not count

    private TextToSpeech voice;
    private boolean voiceReady; // it has answered, and speaks German
    private boolean voiceStarting;
    private String waiting; // for the voice

    private Announcer(Context context) {
        this.context = context.getApplicationContext();
        HandlerThread thread = new HandlerThread(TAG);
        thread.start();
        handler = new Handler(thread.getLooper());
        audio = (AudioManager) this.context.getSystemService(Context.AUDIO_SERVICE);
        focusListener = change -> {
            // A call or another voice. The music that plays on quietly is no loss
            if (change == AudioManager.AUDIOFOCUS_LOSS || change == AudioManager.AUDIOFOCUS_LOSS_TRANSIENT)
                handler.post(this::finish);
        };
    }

    /**
     * Replaces the current announcement.
     *
     * @param files    names of recordings one after the other, a line each. Empty: there is none
     * @param sentence the same for the voice of Android
     * @param volume   of the voice, 0 to 1
     * @param lowMusic the music becomes much quieter than usual
     */
    public static synchronized void play(Context context, String files, String sentence, float volume, boolean lowMusic) {
        if (instance == null)
            instance = new Announcer(context);
        Announcer announcer = instance;
        announcer.handler.post(() -> {
            announcer.volume = volume;
            announcer.lowMusic = lowMusic;
            announcer.begin(files, sentence);
        });
    }

    public static synchronized void stop() {
        if (instance != null)
            instance.handler.post(instance::finish);
    }

    private void begin(String files, String sentence) {
        // The focus is kept: the music would come up for a moment
        silence();
        handler.postDelayed(timeout, LONGEST_MS);
        if (!files.isEmpty()) {
            if (!requestFocus() || playFiles(files))
                return;
        }
        speak(sentence);
    }

    /** False if one of them cannot be played, then none is. */
    private boolean playFiles(String files) {
        final int number = current;
        try {
            for (String file : files.split("\n")) {
                MediaPlayer player = new MediaPlayer();
                players.add(player);
                player.setAudioAttributes(attributes);
                try (AssetFileDescriptor asset = context.getAssets().openFd(FOLDER + file + ".mp3")) {
                    player.setDataSource(asset.getFileDescriptor(), asset.getStartOffset(), asset.getLength());
                }
                player.setOnErrorListener((failed, what, extra) -> {
                    QLog.e(TAG, "playing failed: " + what + " " + extra);
                    finish(number);
                    return true;
                });
                player.setVolume(volume, volume);
                player.prepare();
            }
            // Android starts the next one itself, without a gap
            for (int i = 1; i < players.size(); i++)
                players.get(i - 1).setNextMediaPlayer(players.get(i));
            players.get(players.size() - 1).setOnCompletionListener(done -> finish(number));
            players.get(0).start();
            QLog.d(TAG, "plays " + files.replace('\n', '+'));
            return true;
        } catch (IOException | RuntimeException e) {
            QLog.e(TAG, "no recording for " + files.replace('\n', '+'), e);
            releasePlayers();
            return false;
        }
    }

    private void speak(String sentence) {
        if (voiceReady) {
            if (!requestFocus())
                return;
            Bundle options = new Bundle();
            options.putFloat(TextToSpeech.Engine.KEY_PARAM_VOLUME, volume);
            // The number tells its callbacks apart
            if (voice.speak(sentence, TextToSpeech.QUEUE_FLUSH, options, String.valueOf(current)) != TextToSpeech.SUCCESS) {
                QLog.e(TAG, "the voice of Android does not speak");
                dropVoice(); // its service may be gone, the next sentence starts it again
                finish();
            }
            return;
        }
        abandonFocus(); // the music stays as it is until there is a voice
        waiting = sentence;
        final int number = current;
        handler.postDelayed(() -> {
            if (waiting != null)
                finish(number);
        }, LATEST_START_MS);
        if (!voiceStarting) {
            voiceStarting = true;
            voice = new TextToSpeech(context, status -> handler.post(() -> voiceStarted(status)));
        }
    }

    private void voiceStarted(int status) {
        voiceStarting = false;
        voiceReady = status == TextToSpeech.SUCCESS
                && voice.setLanguage(Locale.GERMANY) >= TextToSpeech.LANG_AVAILABLE;
        if (!voiceReady) {
            // Another language would read German words, so rather nothing. Asked again with the next sentence
            QLog.d(TAG, "no German voice, nothing is said");
            dropVoice();
            if (waiting != null)
                finish();
            return;
        }
        voice.setAudioAttributes(attributes);
        voice.setOnUtteranceProgressListener(new UtteranceProgressListener() {
            @Override
            public void onStart(String id) {}

            @Override
            public void onDone(String id) {
                handler.post(() -> finish(Integer.parseInt(id)));
            }

            @Override
            public void onError(String id) {
                handler.post(() -> finish(Integer.parseInt(id)));
            }
        });
        if (waiting != null) {
            String sentence = waiting;
            waiting = null;
            speak(sentence);
        }
    }

    private void dropVoice() {
        voiceReady = false;
        if (voice != null)
            voice.shutdown();
        voice = null;
    }

    private void finish(int number) {
        if (number == current)
            finish();
    }

    /** The end of every announcement, whatever has happened: silence, and the music is as before. */
    private void finish() {
        silence();
        abandonFocus();
    }

    private void abandonFocus() {
        if (!focused)
            return;
        focused = false;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O)
            audio.abandonAudioFocusRequest(focusRequest);
        else
            audio.abandonAudioFocus(focusListener);
        QLog.d(TAG, "gives the audio focus back");
    }

    private void silence() {
        current++;
        waiting = null;
        handler.removeCallbacks(timeout);
        releasePlayers();
        if (voiceReady)
            voice.stop();
    }

    private void releasePlayers() {
        // From the last one: none can start its next one any more
        for (int i = players.size() - 1; i >= 0; i--)
            players.get(i).release();
        players.clear();
    }

    /** Without the focus nothing is said, this announcement is over then. */
    private boolean requestFocus() {
        if (focused && focusedLow == lowMusic)
            return true;
        abandonFocus(); // the volume has been changed meanwhile
        int result;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            // An app cannot say how quiet the music becomes. Android knows two degrees: about -14 dB, and about -35 dB
            // when an assistant speaks. The voice itself is played with the other attributes in both cases
            AudioAttributes asking = !lowMusic ? attributes : new AudioAttributes.Builder(attributes)
                    .setUsage(AudioAttributes.USAGE_ASSISTANT)
                    .build();
            focusRequest = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN_TRANSIENT_MAY_DUCK)
                    .setAudioAttributes(asking)
                    .setOnAudioFocusChangeListener(focusListener, handler)
                    .build();
            result = audio.requestAudioFocus(focusRequest);
        } else {
            result = audio.requestAudioFocus(focusListener, AudioManager.STREAM_MUSIC,
                    AudioManager.AUDIOFOCUS_GAIN_TRANSIENT_MAY_DUCK);
        }
        focused = result == AudioManager.AUDIOFOCUS_REQUEST_GRANTED;
        focusedLow = lowMusic;
        if (!focused) {
            QLog.d(TAG, "no audio focus, nothing is said");
            finish();
        }
        return focused;
    }
}
