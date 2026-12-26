package id.fathi.raybridge.render;

import java.util.Arrays;
import java.util.Locale;

/** Merekam waktu frame untuk perbandingan DLSS/RT aktif dan nonaktif. */
public final class FrameStats {
    private long[] nanos = new long[4096];
    private int count;

    public void add(long frameNanos) {
        if (frameNanos <= 0) {
            return;
        }
        if (count == nanos.length) {
            nanos = Arrays.copyOf(nanos, count * 2);
        }
        nanos[count++] = frameNanos;
    }

    public void clear() {
        count = 0;
    }

    public int count() {
        return count;
    }

    public Summary summarize() {
        if (count == 0) {
            return new Summary(0, 0, 0, 0, 0, 0);
        }
        long[] sorted = Arrays.copyOf(nanos, count);
        Arrays.sort(sorted);
        long total = 0;
        for (long n : sorted) {
            total += n;
        }
        // 1% low = FPS rata-rata dari 1% frame terlambat.
        int slow = Math.max(1, count / 100);
        long slowTotal = 0;
        for (int i = count - slow; i < count; i++) {
            slowTotal += sorted[i];
        }
        // Stutter = frame yang memakan lebih dari 2x median.
        long median = sorted[count / 2];
        int stutters = 0;
        for (long n : sorted) {
            if (n > median * 2) {
                stutters++;
            }
        }
        return new Summary(count, 1e9 * count / total, 1e9 * slow / slowTotal, median / 1e6,
                sorted[(int) Math.min(count - 1L, count * 99L / 100)] / 1e6, stutters);
    }

    public record Summary(int frames, double averageFps, double onePercentLowFps, double medianMs, double p99Ms,
                          int stutters) {
        public static final String CSV_HEADER = "frame,fps_rata2,fps_1persen_terendah,median_ms,p99_ms,stutter";

        public String csv() {
            return String.format(Locale.ROOT, "%d,%.2f,%.2f,%.3f,%.3f,%d", frames, averageFps, onePercentLowFps,
                    medianMs, p99Ms, stutters);
        }
    }
}
