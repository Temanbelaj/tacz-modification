package id.fathi.raybridge.nativebridge;

import java.nio.ByteBuffer;

/**
 * Deklarasi JNI. Semua fungsi wajib dipanggil dari Render thread dengan konteks OpenGL aktif.
 * Fungsi yang mengembalikan String memberi null bila berhasil, atau pesan kesalahan.
 */
public final class NativeBridge {
    /** Naikkan bersama kAbiVersion di jni_bridge.cpp setiap kali signature atau tata letak data berubah. */
    public static final int ABI_VERSION = 1;

    public static final int INIT_VALIDATION = 1;
    public static final int INIT_CPU_SYNC = 2;
    public static final int CONFIGURE_DLSS = 1;
    public static final int CONFIGURE_RAY_TRACING = 2;
    public static final int DEPTH_STATIC = 0;
    public static final int DEPTH_WORLD = 1;
    public static final int DEPTH_HAND = 2;

    private NativeBridge() {
    }

    public static native int abiVersion();

    public static native String init(String dataDir, String dlssDir, int flags);

    public static native void shutdown();

    public static native String report();

    /** @return {w, h, minW, minH, maxW, maxH}, atau null kalau mode tidak tersedia */
    public static native int[] dlssSizes(int outputWidth, int outputHeight, int mode);

    public static native String configure(int maxRenderWidth, int maxRenderHeight, int outputWidth, int outputHeight,
                                          int mode, int flags);

    /** Membebaskan VRAM target render dan fitur DLSS saat kedua fitur dimatikan. */
    public static native void releaseTargets();

    public static native String captureDepth(int stage, int texture, int width, int height);

    public static native String renderFrame(int colorTexture, int width, int height, int targetFramebuffer,
                                            ByteBuffer frame, int maxSectionBuilds);

    public static native String setSection(int x, int y, int z, int solid, int foliage, int water, ByteBuffer quads,
                                           ByteBuffer lights);

    public static native void removeSection(int x, int y, int z);

    public static native void clearScene();

    /** Waktu GPU: scene, motion, trace, denoise, composite, dlss (ms); lalu section, antre, segitiga, byte AS, byte total, byte DLSS. */
    public static native double[] stats();
}
