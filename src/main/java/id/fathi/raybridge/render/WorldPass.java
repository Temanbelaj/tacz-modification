package id.fathi.raybridge.render;

/**
 * Penanda ringan bahwa dunia sedang digambar pada resolusi DLSS. Dipisah dari FramePipeline karena dibaca
 * mixin RenderTarget sejak awal game, sebelum kelas-kelas lain boleh dimuat.
 */
public final class WorldPass {
    private static boolean scaled;

    private WorldPass() {
    }

    public static boolean scaled() {
        return scaled;
    }

    static void setScaled(boolean value) {
        scaled = value;
    }
}
