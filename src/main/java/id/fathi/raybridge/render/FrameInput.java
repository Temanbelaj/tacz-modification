package id.fathi.raybridge.render;

import org.joml.Matrix4d;
import org.joml.Matrix4f;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/**
 * Data per frame untuk native. Tata letak byte harus sama dengan struct FrameUniforms di
 * native/src/frame_input.h dan FrameBlock di native/shaders/common.glsl.
 */
public final class FrameInput {
    public static final int MAX_ENTITY_BOXES = 64;
    public static final int FLAG_STATIC_DEPTH = 1;
    public static final int FLAG_RAY_TRACING = 2;
    public static final int FLAG_REFLECTIONS = 4;
    public static final int FLAG_SHADER_HAND = 8;

    static final int INV_VIEW_PROJ = 0;
    static final int VIEW_PROJ = 64;
    static final int PREV_VIEW_PROJ = 128;
    static final int CAM_DELTA = 192;
    static final int SUN_DIR = 208;
    static final int SUN_COLOR = 224;
    static final int SKY_COLOR = 240;
    static final int RT0 = 256;
    static final int RT1 = 272;
    static final int CAM_OFFSET = 288;
    static final int JITTER = 304;
    static final int INTS = 336;
    static final int ANCHOR = 352;
    static final int BOXES = 368;
    public static final int BYTES = BOXES + MAX_ENTITY_BOXES * 48;

    private final ByteBuffer buffer = ByteBuffer.allocateDirect(BYTES).order(ByteOrder.nativeOrder());
    private int boxes;

    public ByteBuffer buffer() {
        return buffer;
    }

    /**
     * @param view          rotasi kamera (dunia relatif kamera -> ruang pandang)
     * @param projection    proyeksi yang dipakai Minecraft, SUDAH termasuk jitter dan view bobbing
     * @param jitterX       geseran geometri dalam piksel render, y ke bawah
     * @param unjitteredOut diisi view-projection tanpa jitter; simpan untuk frame berikutnya
     */
    public void matrices(Matrix4f view, Matrix4f projection, Matrix4f previousViewProjection, float jitterX,
                         float jitterY, int width, int height, Matrix4f unjitteredOut) {
        Matrix4d jittered = new Matrix4d(projection).mul(new Matrix4d(view));
        put(INV_VIEW_PROJ, new Matrix4f(new Matrix4d(jittered).invert()));
        unjitteredOut.set(new Matrix4d().translation(-2.0 * jitterX / width, 2.0 * jitterY / height, 0.0).mul(jittered));
        put(VIEW_PROJ, unjitteredOut);
        put(PREV_VIEW_PROJ, previousViewProjection == null ? unjitteredOut : previousViewProjection);
    }

    /** Matriks jitter yang dikalikan di depan proyeksi. Tanda y berlawanan karena NDC OpenGL mengarah ke atas. */
    public static Matrix4f jitterProjection(Matrix4f projection, float jitterX, float jitterY, int width, int height) {
        return new Matrix4f().translation(2.0F * jitterX / width, -2.0F * jitterY / height, 0.0F).mul(projection);
    }

    public void camera(double dx, double dy, double dz, double offsetX, double offsetY, double offsetZ, int anchorX,
                       int anchorY, int anchorZ) {
        put4(CAM_DELTA, (float) dx, (float) dy, (float) dz, 0.0F);
        put4(CAM_OFFSET, (float) offsetX, (float) offsetY, (float) offsetZ, 0.0F);
        buffer.putInt(ANCHOR, anchorX).putInt(ANCHOR + 4, anchorY).putInt(ANCHOR + 8, anchorZ);
    }

    public void sun(float x, float y, float z, float intensity, float r, float g, float b, float angularRadius) {
        put4(SUN_DIR, x, y, z, intensity);
        put4(SUN_COLOR, r, g, b, angularRadius);
    }

    public void sky(float r, float g, float b, float cameraSkyLight) {
        put4(SKY_COLOR, r, g, b, cameraSkyLight);
    }

    public void rayTracing(float aoRadius, float aoStrength, float giStrength, float shadowStrength, float giDistance,
                           float reflectionStrength, float seconds) {
        put4(RT0, aoRadius, aoStrength, giStrength, shadowStrength);
        put4(RT1, giDistance, reflectionStrength, seconds, 0.0F);
    }

    /** Masukan lightmap Minecraft, supaya pantulan seterang dunia yang dilihat langsung. Panggil setelah camera dan rayTracing. */
    public void lightmap(float skyDarken, float brightness) {
        buffer.putFloat(RT1 + 12, skyDarken).putFloat(CAM_OFFSET + 12, brightness);
    }

    public void frame(int index, float jitterX, float jitterY, float frameMs, int flags, boolean reset, int debugView) {
        put4(JITTER, jitterX, jitterY, frameMs, 0.0F);
        buffer.putInt(INTS, index).putInt(INTS + 4, boxes).putInt(INTS + 8, flags).putInt(INTS + 12, reset ? 1 : 0);
        buffer.putInt(ANCHOR + 12, debugView);
    }

    public void clearBoxes() {
        boxes = 0;
    }

    /** Kotak entity relatif kamera beserta perpindahannya sejak frame lalu. */
    public boolean addBox(float minX, float minY, float minZ, float maxX, float maxY, float maxZ, float dx, float dy,
                          float dz) {
        if (boxes >= MAX_ENTITY_BOXES) {
            return false;
        }
        int at = BOXES + boxes++ * 48;
        put4(at, minX, minY, minZ, 0.0F);
        put4(at + 16, maxX, maxY, maxZ, 0.0F);
        put4(at + 32, dx, dy, dz, 0.0F);
        return true;
    }

    public int boxCount() {
        return boxes;
    }

    private void put(int offset, Matrix4f m) {
        m.get(offset, buffer);
    }

    private void put4(int offset, float a, float b, float c, float d) {
        buffer.putFloat(offset, a).putFloat(offset + 4, b).putFloat(offset + 8, c).putFloat(offset + 12, d);
    }
}
