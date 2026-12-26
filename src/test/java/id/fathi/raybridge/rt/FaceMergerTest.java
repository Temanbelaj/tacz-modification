package id.fathi.raybridge.rt;

import org.junit.jupiter.api.Test;

import java.nio.ByteBuffer;
import java.util.Random;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

class FaceMergerTest {

    /** Hasil gabungan harus menutup tepat sel yang diisi, sekali saja, dengan material yang sama. */
    @Test
    void mergedQuadsCoverExactlyTheInput() {
        Random random = new Random(5);
        for (int face = 0; face < 6; face++) {
            for (int run = 0; run < 200; run++) {
                long[] cells = new long[256];
                FaceMerger merger = new FaceMerger();
                merger.clear();
                for (int i = 0; i < 256; i++) {
                    int kind = random.nextInt(1 + run % 4 + 1);
                    if (kind > 0) {
                        cells[i] = FaceMerger.key(0x102030 * kind & 0xFFFFFF, kind, 15 - kind, kind);
                        merger.set(i & 15, i >> 4, cells[i]);
                    }
                }
                QuadBuffer out = new QuadBuffer();
                out.clear();
                merger.flush(out, 1, face, 48);
                out.pack();
                long[] covered = new long[256];
                for (int q = 0; q < out.count(1); q++) {
                    ByteBuffer b = out.quads();
                    int x = b.getShort(q * 16) & 0xFFFF;
                    int y = b.getShort(q * 16 + 2) & 0xFFFF;
                    int z = b.getShort(q * 16 + 4) & 0xFFFF;
                    int w = b.getShort(q * 16 + 6) & 0xFFFF;
                    int h = b.getShort(q * 16 + 8) & 0xFFFF;
                    assertEquals(face, b.getShort(q * 16 + 10));
                    int material = b.getInt(q * 16 + 12);
                    int light = out.lights().get(q) & 0xFF;
                    int plane = face < 2 ? y : face < 4 ? z : x;
                    int u = face < 4 ? x : z;
                    int v = face < 2 ? z : y;
                    assertEquals(48, plane);
                    long key = FaceMerger.key(material & 0xFFFFFF, material >>> 24, light & 15, light >> 4);
                    for (int j = v / 16; j < (v + h) / 16; j++) {
                        for (int i = u / 16; i < (u + w) / 16; i++) {
                            assertEquals(0L, covered[j * 16 + i], "tumpang tindih");
                            covered[j * 16 + i] = key;
                        }
                    }
                }
                for (int i = 0; i < 256; i++) {
                    assertEquals(cells[i], covered[i]);
                }
            }
        }
    }

    @Test
    void uniformFaceBecomesOneQuad() {
        FaceMerger merger = new FaceMerger();
        for (int i = 0; i < 256; i++) {
            merger.set(i & 15, i >> 4, FaceMerger.key(0x7F7F7F, 0, 15, 0));
        }
        QuadBuffer out = new QuadBuffer();
        out.clear();
        merger.flush(out, 0, 1, 16);
        assertEquals(1, out.count(0));
        assertEquals(1, out.total());
    }

    @Test
    void bufferGrowsAndIgnoresEmptyQuads() {
        QuadBuffer out = new QuadBuffer();
        out.clear();
        for (int i = 0; i < 5000; i++) {
            out.add(i % 3, i % 256, 0, 0, 16, 16, 1, i, 0, 15, 0);
        }
        out.add(0, 0, 0, 0, 0, 16, 1, 0, 0, 0, 0);
        assertEquals(5000, out.total());
        out.pack();
        assertTrue(out.quads().capacity() >= 5000 * 16 && out.lights().capacity() >= 5000);
        // Lapisan disusun berurutan: quad pertama lapisan 1 tepat setelah semua quad lapisan 0.
        assertEquals(1, out.quads().getInt(out.count(0) * 16 + 12) & 0xFFFFFF);
    }
}
