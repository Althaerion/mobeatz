package org.cagnulen.qdomyoszwift;

import static org.junit.Assert.assertEquals;

import org.junit.Test;

public class FreshHeartRateTest {
    private long now = 5_000_000;
    private final FreshHeartRate heart = new FreshHeartRate(() -> now);

    @Test
    public void thereIsNoneBeforeTheFirstValue() {
        assertEquals(0, heart.get());
    }

    @Test
    public void aValueCountsForTenSeconds() {
        heart.set(131);
        assertEquals(131, heart.get());
        now += 9_999;
        assertEquals(131, heart.get());
        now += 1;
        assertEquals(0, heart.get());
        heart.set(128);
        assertEquals(128, heart.get());
    }

    @Test
    public void theSameValueAgainIsANewOne() {
        heart.set(131);
        now += 8_000;
        heart.set(131);
        now += 8_000;
        assertEquals(131, heart.get());
    }

    @Test
    public void aLostBeltHasNone() {
        heart.set(131);
        heart.clear();
        assertEquals(0, heart.get());
    }
}
