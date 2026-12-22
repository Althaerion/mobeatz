package org.cagnulen.qdomyoszwift;

import android.content.Context;
import android.content.Intent;
import android.media.AudioManager;
import android.net.Uri;
import android.os.Build;
import android.os.PowerManager;
import android.provider.Settings;
import android.view.KeyEvent;

/** Mobeatz while another app is in front, called by src/mobeatz/androidbackground.cpp. */
public class TrainingInBackground {
    /** The page of the floating window of Mobeatz, in place of the pages of QZ (FloatingWindowGFG). */
    static final String PAGE = "mobeatz";
    private static final String PAGE_URL = "file:///android_asset/mobeatz/window.html";
    // dp, fits the content of window.html
    private static final int WIDTH = 216;
    private static final int HEIGHT = 76;
    private static final long AWAKE_MS = 10 * 60 * 1000;

    // Written on the Qt thread, read by the page
    static volatile String windowValues = "";
    private static PowerManager.WakeLock wakeLock;

    static boolean isPage(String page) {
        return PAGE.equals(page);
    }

    static String pageUrl() {
        return PAGE_URL;
    }

    /** With the screen off the processor would sleep, and with it the recording. Ends by itself. */
    public static synchronized void keepAwake(Context context) {
        if (wakeLock == null) {
            PowerManager manager = (PowerManager) context.getSystemService(Context.POWER_SERVICE);
            wakeLock = manager.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "Mobeatz:Training");
            wakeLock.setReferenceCounted(false);
        }
        wakeLock.acquire(AWAKE_MS);
    }

    public static boolean mayShowWindow(Context context) {
        return Build.VERSION.SDK_INT < Build.VERSION_CODES.M || Settings.canDrawOverlays(context);
    }

    public static void askForWindow(Context context) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M)
            context.startActivity(new Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
                    Uri.parse("package:" + context.getPackageName())).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    }

    public static void showWindow(Context context) {
        FloatingHandler.show(context, 0, WIDTH, HEIGHT, 100, PAGE);
    }

    public static void hideWindow(Context context) {
        FloatingHandler.hide();
    }

    /**
     * Keys of a headset belong to the music app, also while Mobeatz is in front. Qt would take them, and QZ changes
     * the gear by next and previous.
     */
    static boolean passMediaKey(Context context, KeyEvent event) {
        switch (event.getKeyCode()) {
            case KeyEvent.KEYCODE_HEADSETHOOK:
            case KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE:
            case KeyEvent.KEYCODE_MEDIA_PLAY:
            case KeyEvent.KEYCODE_MEDIA_PAUSE:
            case KeyEvent.KEYCODE_MEDIA_STOP:
            case KeyEvent.KEYCODE_MEDIA_NEXT:
            case KeyEvent.KEYCODE_MEDIA_PREVIOUS:
            case KeyEvent.KEYCODE_MEDIA_REWIND:
            case KeyEvent.KEYCODE_MEDIA_FAST_FORWARD:
                ((AudioManager) context.getSystemService(Context.AUDIO_SERVICE)).dispatchMediaKeyEvent(event);
                return true;
            default:
                return false;
        }
    }

    /** The same launch as the app icon: brings the running app to the front. */
    static Intent openApp(Context context) {
        return new Intent(context, CustomQtActivity.class)
                .setAction(Intent.ACTION_MAIN)
                .addCategory(Intent.CATEGORY_LAUNCHER)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
    }
}
