package org.cagnulen.qdomyoszwift;

/** The last heart rate of a sensor. ANT+ says nothing when a belt is lost: an old value is none. */
class FreshHeartRate {
    static final long LIFETIME_MS = 10_000;

    interface Clock { // LongSupplier needs Android 7
        long now(); // ms, never jumps
    }

    private final Clock clock;
    private int value = 0;
    private long at = 0;

    FreshHeartRate(Clock clock) {
        this.clock = clock;
    }

    synchronized void set(int heartRate) {
        value = heartRate;
        at = clock.now();
    }

    synchronized void clear() {
        value = 0;
    }

    /** 0 if there is none. */
    synchronized int get() {
        return clock.now() - at < LIFETIME_MS ? value : 0;
    }
}
