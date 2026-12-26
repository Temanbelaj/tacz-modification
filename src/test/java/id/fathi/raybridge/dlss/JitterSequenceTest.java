package id.fathi.raybridge.dlss;

import org.junit.jupiter.api.Test;

import java.util.HashSet;
import java.util.Set;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

class JitterSequenceTest {

    @Test
    void phaseCountFollowsDlssGuide() {
        // Panduan DLSS: 8 * (target / render)^2
        assertEquals(8, configured(1920, 1920).phases());
        assertEquals(18, configured(1280, 1920).phases());
        assertEquals(32, configured(960, 1920).phases());
        assertEquals(72, configured(640, 1920).phases());
    }

    @Test
    void offsetsStayInsideOnePixelAndDoNotRepeatWithinACycle() {
        JitterSequence jitter = configured(960, 1920);
        Set<Long> seen = new HashSet<>();
        double sumX = 0;
        double sumY = 0;
        for (int i = 0; i < jitter.phases(); i++) {
            jitter.advance();
            assertTrue(Math.abs(jitter.x()) <= 0.5F && Math.abs(jitter.y()) <= 0.5F);
            assertTrue(seen.add((long) Float.floatToIntBits(jitter.x()) << 32 | Float.floatToIntBits(jitter.y()) & 0xFFFFFFFFL));
            sumX += jitter.x();
            sumY += jitter.y();
        }
        assertEquals(0.0, sumX / jitter.phases(), 0.05);
        assertEquals(0.0, sumY / jitter.phases(), 0.05);
        float x = first(960);
        jitter.advance();
        assertEquals(x, jitter.x(), "siklus berikutnya mulai dari awal");
    }

    private static float first(int renderWidth) {
        JitterSequence s = configured(renderWidth, 1920);
        s.advance();
        return s.x();
    }

    private static JitterSequence configured(int render, int output) {
        JitterSequence s = new JitterSequence();
        s.configure(render, output);
        return s;
    }
}
