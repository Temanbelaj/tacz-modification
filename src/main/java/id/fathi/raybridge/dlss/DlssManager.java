package id.fathi.raybridge.dlss;

import id.fathi.raybridge.nativebridge.NativeBridge;

import java.util.ArrayList;
import java.util.List;

/** Memilih resolusi render lewat kueri resmi "optimal settings" DLSS, jitter, dan resolusi dinamis. */
public final class DlssManager {
    private final JitterSequence jitter = new JitterSequence();
    private final DynamicResolution dynamic = new DynamicResolution();
    private DlssSizes sizes;
    private boolean useDynamic;

    /** @return ukuran untuk mode ini, atau null kalau DLSS tidak menyediakannya */
    public DlssSizes select(int outputWidth, int outputHeight, DlssMode mode, boolean wantDynamic) {
        sizes = DlssSizes.fromNative(NativeBridge.dlssSizes(outputWidth, outputHeight, mode.nativeId()));
        useDynamic = wantDynamic && sizes != null && sizes.isDynamic();
        dynamic.reset();
        if (sizes != null) {
            jitter.configure(sizes.width(), outputWidth);
        }
        return sizes;
    }

    /** Panduan NVIDIA: fitur dibuat pada ukuran terbesar yang akan dipakai, supaya tidak ada alokasi ulang. */
    public int allocationWidth() {
        return useDynamic ? sizes.maxWidth() : sizes.width();
    }

    public int allocationHeight() {
        return useDynamic ? sizes.maxHeight() : sizes.height();
    }

    public int[] renderSize(double frameMs, int targetFps) {
        if (!useDynamic) {
            return new int[] {sizes.width(), sizes.height()};
        }
        dynamic.sample(frameMs, 1000.0 / targetFps);
        return dynamic.size(sizes);
    }

    public JitterSequence jitter() {
        return jitter;
    }

    /** Mode yang benar-benar ditawarkan DLSS untuk resolusi ini; hanya mode ini yang boleh tampil di menu. */
    public static List<DlssMode> availableModes(int outputWidth, int outputHeight) {
        List<DlssMode> out = new ArrayList<>();
        for (DlssMode mode : DlssMode.values()) {
            if (NativeBridge.dlssSizes(outputWidth, outputHeight, mode.nativeId()) != null) {
                out.add(mode);
            }
        }
        return out;
    }
}
