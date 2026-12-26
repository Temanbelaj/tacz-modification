package id.fathi.raybridge.dlss;

/**
 * Menyesuaikan resolusi render di dalam rentang yang diizinkan DLSS supaya waktu frame mendekati target.
 * Perubahannya bertahap dan memakai zona mati, karena lompatan resolusi sendiri menyebabkan frametime tidak stabil.
 */
public final class DynamicResolution {
    private static final int WINDOW = 12;

    private double scale = 1.0;
    private double sum;
    private int samples;

    /** @param frameMs waktu frame terakhir; @param targetMs target, misalnya 16,6 untuk 60 FPS */
    public void sample(double frameMs, double targetMs) {
        if (!(frameMs > 0) || !(targetMs > 0)) {
            return;
        }
        // Lonjakan tunggal (muat chunk, GC) tidak boleh menjatuhkan resolusi.
        sum += Math.min(frameMs, targetMs * 3.0);
        if (++samples < WINDOW) {
            return;
        }
        double average = sum / samples;
        sum = 0.0;
        samples = 0;
        if (average > targetMs * 1.05) {
            scale -= Math.min(0.10, 0.5 * (average / targetMs - 1.0));
        } else if (average < targetMs * 0.88) {
            scale += 0.02;
        }
        scale = Math.max(0.0, Math.min(1.0, scale));
    }

    public void reset() {
        scale = 1.0;
        sum = 0.0;
        samples = 0;
    }

    /** Ukuran render sekarang: 0 = batas minimum, 1 = batas maksimum. Hasil selalu genap dan di dalam rentang. */
    public int[] size(DlssSizes s) {
        int w = lerpEven(s.minWidth(), s.maxWidth());
        int h = lerpEven(s.minHeight(), s.maxHeight());
        return new int[] {w, h};
    }

    private int lerpEven(int min, int max) {
        int v = (int) Math.round(min + (max - min) * scale) & ~1;
        return Math.max(min, Math.min(max, v));
    }

    public double scale() {
        return scale;
    }
}
