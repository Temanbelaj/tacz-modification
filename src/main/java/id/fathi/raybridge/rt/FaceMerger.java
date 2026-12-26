package id.fathi.raybridge.rt;

/**
 * Greedy meshing untuk sisi kubus penuh: sisi bertetangga dengan material dan cahaya sama digabung,
 * supaya struktur akselerasi lebih kecil dan hemat VRAM.
 */
public final class FaceMerger {
    private static final int SIZE = 16;

    /** Kunci 0 = tidak ada sisi. Selain itu gabungan warna, emisi, dan cahaya. */
    private final long[] keys = new long[SIZE * SIZE];

    public void clear() {
        java.util.Arrays.fill(keys, 0L);
    }

    public static long key(int rgb, int emission, int sky, int block) {
        return 1L << 40 | (long) (sky & 15) << 32 | (long) (block & 15) << 36 | (long) (emission & 15) << 24
                | rgb & 0xFFFFFF;
    }

    public void set(int u, int v, long key) {
        keys[v * SIZE + u] = key;
    }

    /**
     * @param plane posisi bidang sisi di sumbu normal, dalam 1/16 blok (0..256)
     */
    public void flush(QuadBuffer out, int layer, int face, int plane) {
        for (int v = 0; v < SIZE; v++) {
            for (int u = 0; u < SIZE; u++) {
                long key = keys[v * SIZE + u];
                if (key == 0L) {
                    continue;
                }
                int w = 1;
                while (u + w < SIZE && keys[v * SIZE + u + w] == key) {
                    w++;
                }
                int h = 1;
                grow:
                while (v + h < SIZE) {
                    for (int i = 0; i < w; i++) {
                        if (keys[(v + h) * SIZE + u + i] != key) {
                            break grow;
                        }
                    }
                    h++;
                }
                for (int j = 0; j < h; j++) {
                    for (int i = 0; i < w; i++) {
                        keys[(v + j) * SIZE + u + i] = 0L;
                    }
                }
                emit(out, layer, face, plane, u, v, w, h, key);
            }
        }
    }

    private static void emit(QuadBuffer out, int layer, int face, int plane, int u, int v, int w, int h, long key) {
        int x;
        int y;
        int z;
        if (face < 2) {
            x = u * 16;
            y = plane;
            z = v * 16;
        } else if (face < 4) {
            x = u * 16;
            y = v * 16;
            z = plane;
        } else {
            x = plane;
            y = v * 16;
            z = u * 16;
        }
        out.add(layer, x, y, z, w * 16, h * 16, face, (int) key & 0xFFFFFF, (int) (key >> 24) & 15,
                (int) (key >> 32) & 15, (int) (key >> 36) & 15);
    }
}
