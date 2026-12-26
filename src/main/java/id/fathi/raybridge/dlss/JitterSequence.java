package id.fathi.raybridge.dlss;

/**
 * Jitter sub-piksel dari deret Halton(2,3), sesuai anjuran panduan DLSS:
 * jumlah fase = 8 * (resolusi target / resolusi render)^2.
 */
public final class JitterSequence {
    private static final int BASE_PHASES = 8;

    private int phases = BASE_PHASES;
    private int index;
    private float x;
    private float y;

    public void configure(int renderWidth, int outputWidth) {
        double ratio = (double) outputWidth / Math.max(1, renderWidth);
        int wanted = Math.max(BASE_PHASES, (int) Math.ceil(BASE_PHASES * ratio * ratio - 1e-6));
        if (wanted != phases) {
            phases = wanted;
            index = 0;
        }
    }

    /** Maju satu frame. Nilai selalu di antara -0,5 dan +0,5 piksel render, y ke bawah. */
    public void advance() {
        index = index % phases + 1;
        x = halton(index, 2) - 0.5F;
        y = halton(index, 3) - 0.5F;
    }

    public float x() {
        return x;
    }

    public float y() {
        return y;
    }

    public int phases() {
        return phases;
    }

    static float halton(int i, int base) {
        double f = 1.0;
        double r = 0.0;
        while (i > 0) {
            f /= base;
            r += f * (i % base);
            i /= base;
        }
        return (float) r;
    }
}
