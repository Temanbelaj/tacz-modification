package id.fathi.raybridge.render;

import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.assertEquals;

class FrameStatsTest {

    @Test
    void summarisesFrameTimes() {
        FrameStats stats = new FrameStats();
        for (int i = 0; i < 9900; i++) {
            stats.add(10_000_000L); // 100 FPS
        }
        for (int i = 0; i < 100; i++) {
            stats.add(40_000_000L); // 25 FPS
        }
        FrameStats.Summary s = stats.summarize();
        assertEquals(10000, s.frames());
        assertEquals(1e4 / 103.0, s.averageFps(), 1e-6);
        assertEquals(25.0, s.onePercentLowFps(), 1e-6);
        assertEquals(10.0, s.medianMs(), 1e-9);
        assertEquals(100, s.stutters());
        assertEquals(FrameStats.Summary.CSV_HEADER.split(",").length, s.csv().split(",").length);
    }

    @Test
    void emptyIsSafe() {
        assertEquals(0, new FrameStats().summarize().frames());
    }
}
