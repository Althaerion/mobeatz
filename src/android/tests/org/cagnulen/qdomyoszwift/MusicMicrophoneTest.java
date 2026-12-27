package org.cagnulen.qdomyoszwift;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.media.AudioDeviceInfo;
import org.junit.Test;

public class MusicMicrophoneTest {
    @Test
    public void everyWayToAHeadphoneCounts() {
        int[] headphones = {AudioDeviceInfo.TYPE_WIRED_HEADSET, AudioDeviceInfo.TYPE_WIRED_HEADPHONES,
                AudioDeviceInfo.TYPE_BLUETOOTH_A2DP, AudioDeviceInfo.TYPE_BLUETOOTH_SCO, AudioDeviceInfo.TYPE_USB_HEADSET,
                AudioDeviceInfo.TYPE_HEARING_AID, AudioDeviceInfo.TYPE_BLE_HEADSET};
        for (int type : headphones)
            assertTrue("type " + type, MusicMicrophone.isHeadphone(type));
    }

    @Test
    public void whatEveryPhoneHasDoesNot() {
        int[] phone = {AudioDeviceInfo.TYPE_BUILTIN_SPEAKER, AudioDeviceInfo.TYPE_BUILTIN_EARPIECE,
                AudioDeviceInfo.TYPE_BUILTIN_SPEAKER_SAFE, AudioDeviceInfo.TYPE_TELEPHONY};
        for (int type : phone)
            assertFalse("type " + type, MusicMicrophone.isHeadphone(type));
    }

    @Test
    public void theTimeOfASampleComesFromAnotherOne() {
        // Android knows: sample 44100 was heard at 10 s. 22050 were read, so the next one is half a second older
        assertEquals(9_500_000_000L, MusicMicrophone.timeOfNext(44100, 10_000_000_000L, 22050, 44100));
        assertEquals(10_100_000_000L, MusicMicrophone.timeOfNext(44100, 10_000_000_000L, 48510, 44100));
    }

    @Test
    public void theTimeIsStillRightAfterHours() {
        long frames = 3L * 3600 * 44100;
        assertEquals(20_000_000_000L, MusicMicrophone.timeOfNext(frames, 20_000_000_000L, frames, 44100));
        assertEquals(20_000_000_000L - 3L * 3600 * 1_000_000_000L, MusicMicrophone.timeOfNext(frames, 20_000_000_000L, 0, 44100));
    }
}
