package id.fathi.raybridge.rt;

import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

class SurfaceColorsTest {

    private static float[] sprite(int rgb, float alpha) {
        float[] s = new float[4];
        for (int i = 0; i < 3; i++) {
            s[i] = (float) Math.pow((rgb >> 16 - 8 * i & 255) / 255.0, 2.2) * alpha;
        }
        s[3] = alpha;
        return s;
    }

    @Test
    void tintOnlyAffectsTintedPart() {
        SurfaceColors.Face side = new SurfaceColors.Face();
        side.add(sprite(0x866043, 1.0F), 1.0F, -1);
        side.add(sprite(0x969696, 0.25F), 1.0F, 0);
        assertTrue(side.finish());
        int green = side.tinted(0x00FF00);
        int blue = side.tinted(0x0000FF);
        assertEquals(green >> 16 & 255, blue >> 16 & 255, "merah hanya berasal dari tanah");
        assertTrue((green >> 8 & 255) > (blue >> 8 & 255));
        assertEquals(green, side.tinted(0x00FF00));
    }

    @Test
    void transparentPixelsDoNotDarkenTheColor() {
        SurfaceColors.Face leaves = new SurfaceColors.Face();
        leaves.add(sprite(0x808080, 0.3F), 1.0F, 0);
        assertTrue(leaves.finish());
        assertEquals(0x808080, leaves.tinted(0xFFFFFF));
    }

    @Test
    void emptyFaceIsReported() {
        SurfaceColors.Face face = new SurfaceColors.Face();
        face.add(null, 1.0F, -1);
        assertFalse(face.finish());
    }

    @Test
    void areaComesFromVertexPositions() {
        int[] v = new int[32];
        float[][] p = {{0, 1, 0}, {1, 1, 0}, {1, 1, 0.5F}, {0, 1, 0.5F}};
        for (int i = 0; i < 4; i++) {
            for (int a = 0; a < 3; a++) {
                v[i * 8 + a] = Float.floatToRawIntBits(p[i][a]);
            }
        }
        assertEquals(0.5F, SurfaceColors.area(v), 1e-6F);
    }
}
