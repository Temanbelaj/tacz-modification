package id.fathi.raybridge.gpu;

import id.fathi.raybridge.nativebridge.NativeRuntime;
import org.lwjgl.opengl.GL;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GLCapabilities;

import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Pemeriksaan dari sisi OpenGL sebelum native dimuat, dan ringkasan lengkap untuk pengguna. */
public final class GpuCompatibilityChecker {
    private GpuCompatibilityChecker() {
    }

    /** @return alasan penolakan, atau null kalau native boleh dimuat */
    public static String quickCheck() {
        String os = System.getProperty("os.name", "").toLowerCase(Locale.ROOT);
        boolean windows = os.contains("win");
        if (!windows && !os.contains("linux")) {
            return "Raybridge hanya mendukung Windows dan Linux 64-bit";
        }
        GLCapabilities caps = GL.getCapabilities();
        boolean memory = caps.GL_EXT_memory_object
                && (windows ? caps.GL_EXT_memory_object_win32 : caps.GL_EXT_memory_object_fd);
        if (!memory) {
            return "Driver OpenGL (" + renderer() + ") tidak menyediakan GL_EXT_memory_object. "
                    + "Pastikan game berjalan di GPU NVIDIA, bukan grafis Intel";
        }
        return null;
    }

    public static String renderer() {
        String name = GL11.glGetString(GL11.GL_RENDERER);
        return name == null ? "tidak dikenal" : name;
    }

    /** Baris siap tampil untuk /raybridge status. Memuat backend native kalau belum. */
    public static List<String> describe() {
        List<String> out = new ArrayList<>();
        out.add("OpenGL: " + renderer() + " | " + GL11.glGetString(GL11.GL_VERSION));
        if (!NativeRuntime.ensureStarted()) {
            out.add("Backend native: GAGAL - " + NativeRuntime.problem());
            return out;
        }
        GpuReport r = NativeRuntime.report();
        out.add("Vulkan " + r.get("vulkan") + ": " + r.get("gpu") + " | driver " + r.get("driver") + " | VRAM "
                + r.vramMegabytes() + " MB");
        out.add("Berbagi memori OpenGL-Vulkan: " + yes(r.flag("externalMemory")) + ", sinkronisasi "
                + (r.flag("cpuSync") ? "CPU (lambat)" : "semaphore GPU"));
        out.add("Ray tracing perangkat keras: " + yes(r.rayQueryAvailable()));
        out.add(r.dlssAvailable() ? "DLSS: tersedia" : "DLSS: tidak tersedia - " + r.get("dlssReason"));
        if (!r.dlssAvailable() && !Files.exists(NativeRuntime.directory().resolve("nvngx_dlss.dll"))) {
            out.add("nvngx_dlss.dll belum ada di " + NativeRuntime.directory());
        }
        return out;
    }

    private static String yes(boolean value) {
        return value ? "ya" : "tidak";
    }
}
