package id.fathi.raybridge.rt;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/**
 * Menampung quad satu section dalam format PackedQuad native (16 byte per quad, satuan 1/16 blok),
 * dipisah per lapisan: 0 = solid, 1 = daun, 2 = air.
 */
public final class QuadBuffer {
    public static final int LAYERS = 3;
    public static final int MAX_QUADS = 65535;

    private int[][] data = new int[LAYERS][4 * 256];
    private byte[][] light = new byte[LAYERS][256];
    private final int[] counts = new int[LAYERS];
    private ByteBuffer quads = ByteBuffer.allocateDirect(16 * 1024).order(ByteOrder.nativeOrder());
    private ByteBuffer lights = ByteBuffer.allocateDirect(1024).order(ByteOrder.nativeOrder());

    public void clear() {
        java.util.Arrays.fill(counts, 0);
    }

    /**
     * @param face  urutan Direction: 0 bawah, 1 atas, 2 utara, 3 selatan, 4 barat, 5 timur
     * @param sizeU ukuran sepanjang X (atau Z untuk barat/timur); @param sizeV sepanjang Z (atas/bawah) atau Y
     */
    public void add(int layer, int x, int y, int z, int sizeU, int sizeV, int face, int rgb, int emission, int sky,
                    int block) {
        int n = counts[layer];
        if (n >= MAX_QUADS || sizeU <= 0 || sizeV <= 0) {
            return;
        }
        if (n == light[layer].length) {
            data[layer] = java.util.Arrays.copyOf(data[layer], data[layer].length * 2);
            light[layer] = java.util.Arrays.copyOf(light[layer], n * 2);
        }
        int[] d = data[layer];
        int at = n * 4;
        d[at] = x | y << 16;
        d[at + 1] = z | sizeU << 16;
        d[at + 2] = sizeV | face << 16;
        d[at + 3] = rgb & 0xFFFFFF | (emission & 15) << 24;
        light[layer][n] = (byte) (sky & 15 | (block & 15) << 4);
        counts[layer] = n + 1;
    }

    public int count(int layer) {
        return counts[layer];
    }

    public int total() {
        return counts[0] + counts[1] + counts[2];
    }

    /** Menyusun semua lapisan berurutan ke direct buffer yang dibaca native. */
    public void pack() {
        int total = total();
        if (quads.capacity() < total * 16) {
            quads = ByteBuffer.allocateDirect(total * 24).order(ByteOrder.nativeOrder());
            lights = ByteBuffer.allocateDirect(total * 2).order(ByteOrder.nativeOrder());
        } else if (lights.capacity() < total) {
            lights = ByteBuffer.allocateDirect(total * 2).order(ByteOrder.nativeOrder());
        }
        quads.clear();
        lights.clear();
        for (int layer = 0; layer < LAYERS; layer++) {
            quads.asIntBuffer().put(data[layer], 0, counts[layer] * 4);
            quads.position(quads.position() + counts[layer] * 16);
            lights.put(light[layer], 0, counts[layer]);
        }
    }

    public ByteBuffer quads() {
        return quads;
    }

    public ByteBuffer lights() {
        return lights;
    }
}
