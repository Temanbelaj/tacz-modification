package id.fathi.raybridge.dlss;

import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

class DynamicResolutionTest {
    private static final DlssSizes SIZES = new DlssSizes(1280, 720, 960, 540, 1920, 1080);

    @Test
    void convergesWhenGpuTimeScalesWithPixels() {
        DynamicResolution d = new DynamicResolution();
        double target = 1000.0 / 60;
        int[] size = d.size(SIZES);
        double ms = 0;
        for (int i = 0; i < 2000; i++) {
            ms = 4.0 + 22.0 * size[0] * size[1] / (1920.0 * 1080.0); // 26 ms pada resolusi penuh
            d.sample(ms, target);
            size = d.size(SIZES);
            assertTrue(size[0] >= 960 && size[0] <= 1920 && size[1] >= 540 && size[1] <= 1080);
            assertEquals(0, size[0] % 2);
        }
        assertTrue(ms < target * 1.06 && ms > target * 0.8, "waktu frame akhir " + ms);
    }

    @Test
    void ignoresASingleSpike() {
        DynamicResolution d = new DynamicResolution();
        for (int i = 0; i < 11; i++) {
            d.sample(15.0, 16.6);
        }
        d.sample(400.0, 16.6);
        assertTrue(d.scale() > 0.9, "satu lonjakan tidak boleh menjatuhkan resolusi: " + d.scale());
    }

    @Test
    void invalidTimesAreIgnored() {
        DynamicResolution d = new DynamicResolution();
        d.sample(Double.NaN, 16.6);
        d.sample(-1, 16.6);
        d.sample(10, 0);
        assertArrayEquals(new int[] {1920, 1080}, d.size(SIZES));
    }
}
