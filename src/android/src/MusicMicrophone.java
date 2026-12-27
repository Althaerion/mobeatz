package org.cagnulen.qdomyoszwift;

import android.content.Context;
import android.content.Intent;
import android.media.AudioDeviceInfo;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioRecord;
import android.media.AudioTimestamp;
import android.media.MediaRecorder;
import android.os.Build;

/**
 * The microphone for the beat of the music (Musiktakt), called by src/mobeatz/androidsoundinput.cpp on the Qt thread.
 *
 * Only ever the microphone inside the phone: with the one of a Bluetooth headset Android would switch the headset to the
 * poor sound of a call. For the same reason nothing here asks for the mode of a call. The sound is only in memory, in the
 * buffer of Android and in the array of read(), and never stored or sent.
 */
public class MusicMicrophone {
    private static final String TAG = "MusicMicrophone";
    static final int RATE = 44100; // works on every phone
    private static final int BUFFER_SECONDS = 2; // the app may be busy for a moment

    private static AudioRecord record;
    private static short[] buffer;
    private static long framesRead;
    /** Time of the first sample of the last read(), in ns on the clock of System.nanoTime(). */
    static long firstSample;

    /** Whether the sound goes to something else than the phone itself. A Bluetooth loudspeaker looks the same to apps. */
    static boolean isHeadphone(int type) {
        switch (type) {
            case AudioDeviceInfo.TYPE_WIRED_HEADSET:
            case AudioDeviceInfo.TYPE_WIRED_HEADPHONES:
            case AudioDeviceInfo.TYPE_BLUETOOTH_A2DP:
            case AudioDeviceInfo.TYPE_BLUETOOTH_SCO:
            case AudioDeviceInfo.TYPE_USB_HEADSET:
            case AudioDeviceInfo.TYPE_USB_DEVICE:
            case AudioDeviceInfo.TYPE_HEARING_AID:
            case AudioDeviceInfo.TYPE_BLE_HEADSET:
            case AudioDeviceInfo.TYPE_BLE_SPEAKER:
            case AudioDeviceInfo.TYPE_BLE_BROADCAST:
                return true;
            default:
                return false;
        }
    }

    /**
     * When the first of the next samples was heard.
     *
     * @param frame      a sample that Android knows the time of, counted from the start
     * @param time       this time in ns
     * @param framesRead samples that were read before
     */
    static long timeOfNext(long frame, long time, long framesRead, int rate) {
        return time + (framesRead - frame) * 1_000_000_000L / rate;
    }

    public static boolean headphonesConnected(Context context) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.M)
            return false; // there is no microphone either, see builtIn()
        for (AudioDeviceInfo device : manager(context).getDevices(AudioManager.GET_DEVICES_OUTPUTS)) {
            if (isHeadphone(device.getType()))
                return true;
        }
        return false;
    }

    public static boolean hasMicrophone(Context context) {
        return builtIn(context) != null;
    }

    /** The permission is there and the app in front. False if it is not the microphone inside the phone that runs then. */
    public static synchronized boolean start(Context context, boolean inTraining) {
        stop(context);
        AudioDeviceInfo device = builtIn(context);
        if (device == null || headphonesConnected(context))
            return false;
        AudioFormat format = new AudioFormat.Builder()
                .setSampleRate(RATE)
                .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                .setChannelMask(AudioFormat.CHANNEL_IN_MONO)
                .build();
        try {
            // VOICE_RECOGNITION: the sound as it is, without the filters of a call that remove music
            record = new AudioRecord.Builder()
                    .setAudioSource(MediaRecorder.AudioSource.VOICE_RECOGNITION)
                    .setAudioFormat(format)
                    .setBufferSizeInBytes(Math.max(2 * RATE * BUFFER_SECONDS,
                            AudioRecord.getMinBufferSize(RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT)))
                    .build();
            if (!record.setPreferredDevice(device))
                throw new IllegalStateException("the microphone inside the phone was refused");
            record.startRecording();
            if (record.getRecordingState() != AudioRecord.RECORDSTATE_RECORDING)
                throw new IllegalStateException("not recording");
            framesRead = 0;
            buffer = new short[record.getBufferSizeInFrames()];
            if (!running())
                throw new IllegalStateException("another microphone was chosen");
            if (inTraining)
                context.startService(new Intent(context, MicrophoneService.class));
            QLog.d(TAG, "listens, in training: " + inTraining);
            return true;
        } catch (RuntimeException e) { // also without the permission
            QLog.e(TAG, "not started", e);
            stop(context);
            return false;
        }
    }

    public static synchronized void stop(Context context) {
        if (record == null)
            return;
        close();
        context.stopService(new Intent(context, MicrophoneService.class));
    }

    /** Without the service: it calls this itself when it cannot run. */
    static synchronized void close() {
        if (record == null)
            return;
        record.release(); // stops it too
        record = null;
        buffer = null;
        QLog.d(TAG, "has ended");
    }

    /** False as well when Android has changed to another microphone, then it is over. */
    public static synchronized boolean running() {
        if (record == null)
            return false;
        AudioDeviceInfo routed = record.getRoutedDevice(); // null for a moment after the start
        if (routed == null || routed.getType() == AudioDeviceInfo.TYPE_BUILTIN_MIC)
            return true;
        QLog.e(TAG, "Android uses another microphone, type " + routed.getType());
        close();
        return false;
    }

    /** What was heard since the last call, null for nothing. Its time is in firstSample. */
    public static synchronized short[] read() {
        if (record == null)
            return null;
        int count = record.read(buffer, 0, buffer.length, AudioRecord.READ_NON_BLOCKING);
        if (count < 0) {
            QLog.e(TAG, "reading failed: " + count);
            close();
            return null;
        }
        if (count == 0)
            return null;
        AudioTimestamp stamp = new AudioTimestamp();
        long now = System.nanoTime();
        firstSample = now - count * 1_000_000_000L / RATE;
        if (record.getTimestamp(stamp, AudioTimestamp.TIMEBASE_MONOTONIC) == AudioRecord.SUCCESS) {
            long time = timeOfNext(stamp.framePosition, stamp.nanoTime, framesRead, RATE);
            // Further back than the buffer reaches: some samples were lost while the app was busy
            if (now - time > (BUFFER_SECONDS + 1) * 1_000_000_000L)
                framesRead = stamp.framePosition - count;
            else
                firstSample = time;
        }
        framesRead += count;
        short[] sound = new short[count];
        System.arraycopy(buffer, 0, sound, 0, count);
        java.util.Arrays.fill(buffer, (short) 0);
        return sound;
    }

    public static int rate() {
        return RATE;
    }

    private static AudioDeviceInfo builtIn(Context context) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.N) // getTimestamp()
            return null;
        for (AudioDeviceInfo device : manager(context).getDevices(AudioManager.GET_DEVICES_INPUTS)) {
            if (device.getType() == AudioDeviceInfo.TYPE_BUILTIN_MIC)
                return device;
        }
        return null;
    }

    private static AudioManager manager(Context context) {
        return (AudioManager) context.getSystemService(Context.AUDIO_SERVICE);
    }
}
