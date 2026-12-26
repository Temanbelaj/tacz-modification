package id.fathi.raybridge.compat;

import com.mojang.blaze3d.pipeline.RenderTarget;

import java.lang.reflect.Method;

/**
 * Oculus/Iris hanya memasang ulang tekstur depth ke framebuffer shader kalau nomor versi target utama berubah.
 * Nomor itu dihitung per objek target, jadi dua target berbeda bisa bernomor sama dan shader akan terus memakai
 * depth milik target lama (dunia tidak tergambar). Kelas ini memastikan nomor target pengganti selalu baru.
 */
public final class ShaderDepthVersion {
    private static Method getter;
    private static boolean looked;
    private static int highest;

    private ShaderDepthVersion() {
    }

    /** Dipanggil sebelum target lama dihancurkan dan setelah target pengganti dibuat. */
    public static void remember(RenderTarget target) {
        if (target != null) {
            highest = Math.max(highest, read(target));
        }
    }

    public static void makeUnique(RenderTarget target, int width, int height, boolean osx) {
        int version = read(target);
        if (version < 0 || version > highest) {
            remember(target);
            return;
        }
        // Nomor naik setiap kali buffer dihancurkan; memanggilnya pada target kosong tidak memakan biaya GPU.
        for (int i = version; i <= highest; i++) {
            target.destroyBuffers();
        }
        target.resize(width, height, osx);
        remember(target);
    }

    /** @return -1 kalau Oculus tidak terpasang */
    private static int read(RenderTarget target) {
        if (!looked) {
            looked = true;
            try {
                getter = RenderTarget.class.getMethod("iris$getDepthBufferVersion");
            } catch (ReflectiveOperationException e) {
                getter = null;
            }
        }
        try {
            return getter == null ? -1 : (Integer) getter.invoke(target);
        } catch (ReflectiveOperationException e) {
            return -1;
        }
    }
}
