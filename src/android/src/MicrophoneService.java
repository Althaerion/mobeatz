package org.cagnulen.qdomyoszwift;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import androidx.core.app.NotificationCompat;

/**
 * Lets MusicMicrophone listen on while another app is in front, and says so. Android wants a service of the type
 * microphone for that, started while Mobeatz is in front. Runs only while the microphone does.
 */
public class MicrophoneService extends Service {
    private static final String TAG = "MicrophoneService";
    private static final String CHANNEL_ID = "mobeatz_microphone";
    private static final int NOTIFICATION_ID = 1339; // the one of the training is 1338

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        if (!MusicMicrophone.running()) { // already over
            stopSelf(startId);
            return START_NOT_STICKY;
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            getSystemService(NotificationManager.class).createNotificationChannel(new NotificationChannel(
                    CHANNEL_ID, "Mikrofon für den Musiktakt", NotificationManager.IMPORTANCE_LOW)); // no sound
        }
        Notification notification = new NotificationCompat.Builder(this, CHANNEL_ID)
                .setContentTitle("Mikrofon für den Musiktakt")
                .setContentText("Mobeatz hört auf den Takt und speichert keinen Ton.")
                .setSmallIcon(R.drawable.ic_stat_qz)
                .setContentIntent(PendingIntent.getActivity(this, 0, TrainingInBackground.openApp(this),
                        PendingIntent.FLAG_IMMUTABLE))
                .setOngoing(true)
                .build();
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R)
                startForeground(NOTIFICATION_ID, notification, ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE);
            else
                startForeground(NOTIFICATION_ID, notification);
        } catch (RuntimeException e) {
            // In the background the microphone would only hear silence then
            QLog.e(TAG, "not in the foreground", e);
            MusicMicrophone.close();
            stopSelf(startId);
        }
        return START_NOT_STICKY;
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
