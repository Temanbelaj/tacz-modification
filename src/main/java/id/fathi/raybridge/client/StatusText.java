package id.fathi.raybridge.client;

import id.fathi.raybridge.nativebridge.NativeBridge;
import id.fathi.raybridge.nativebridge.NativeRuntime;
import id.fathi.raybridge.render.FramePipeline;
import id.fathi.raybridge.rt.RayTracingManager;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Ringkasan kinerja untuk layar F3 dan perintah. */
final class StatusText {
    private StatusText() {
    }

    static List<String> lines() {
        List<String> out = new ArrayList<>();
        out.add("Raybridge: " + FramePipeline.get().status());
        if (!NativeRuntime.running()) {
            return out;
        }
        if (!FramePipeline.get().configured()) {
            return out; // angka terakhir sebelum dijeda akan menyesatkan
        }
        double[] s = NativeBridge.stats();
        out.add(String.format(Locale.ROOT, "GPU ms: motion %.2f, rt %.2f, denoise %.2f, gabung %.2f, dlss %.2f", s[1],
                s[0] + s[2], s[3], s[4], s[5]));
        out.add(String.format(Locale.ROOT, "RT: %d section (%d antre), %dk segitiga, AS %.0f MB", (long) s[6],
                (long) s[7] + RayTracingManager.get().queuedSections(), (long) s[8] / 1000, s[9] / 1048576.0));
        out.add(String.format(Locale.ROOT, "VRAM: mod %.0f MB + DLSS %.0f MB", s[10] / 1048576.0, s[11] / 1048576.0));
        return out;
    }
}
