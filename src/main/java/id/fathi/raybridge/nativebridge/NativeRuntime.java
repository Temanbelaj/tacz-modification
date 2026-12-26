package id.fathi.raybridge.nativebridge;

import id.fathi.raybridge.Raybridge;
import id.fathi.raybridge.config.RaybridgeConfig;
import id.fathi.raybridge.gpu.GpuCompatibilityChecker;
import id.fathi.raybridge.gpu.GpuReport;
import net.minecraftforge.fml.loading.FMLPaths;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;

/** Siklus hidup backend native. Dimulai saat fitur pertama kali dinyalakan, bukan saat game dibuka. */
public final class NativeRuntime {
    private enum State { IDLE, RUNNING, FAILED, CLOSED }

    private static State state = State.IDLE;
    private static String problem = "";
    private static GpuReport report = GpuReport.parse(null);
    private static CrashGuard guard;

    private NativeRuntime() {
    }

    /** Folder log native, DLL hasil ekstraksi, dan tempat menaruh nvngx_dlss.dll. */
    public static Path directory() {
        return FMLPaths.GAMEDIR.get().resolve("raybridge");
    }

    public static boolean running() {
        return state == State.RUNNING;
    }

    /** Game sedang ditutup; backend tidak boleh dimulai lagi. */
    public static boolean closed() {
        return state == State.CLOSED;
    }

    public static String problem() {
        return problem;
    }

    public static GpuReport report() {
        return report;
    }

    public static CrashGuard guard() {
        if (guard == null) {
            guard = new CrashGuard(directory());
        }
        return guard;
    }

    /** Harus dipanggil di Render thread. */
    public static boolean ensureStarted() {
        if (state != State.IDLE) {
            return state == State.RUNNING;
        }
        String blocker = GpuCompatibilityChecker.quickCheck();
        if (blocker != null) {
            return fail(blocker);
        }
        try {
            Files.createDirectories(directory());
            guard().arm();
            NativeLibrary.load(directory());
            int flags = (RaybridgeConfig.VULKAN_VALIDATION.get() ? NativeBridge.INIT_VALIDATION : 0)
                    | (RaybridgeConfig.CPU_SYNC.get() ? NativeBridge.INIT_CPU_SYNC : 0);
            String path = directory().toAbsolutePath().toString();
            String error = NativeBridge.init(path, path, flags);
            if (error != null) {
                guard().disarm();
                return fail(error);
            }
        } catch (IOException e) {
            guard().disarm();
            return fail(e.getMessage());
        }
        report = GpuReport.parse(NativeBridge.report());
        state = State.RUNNING;
        problem = "";
        Raybridge.LOGGER.info("Backend native aktif: {}", report.values());
        return true;
    }

    /** Memberi kesempatan mencoba lagi setelah pengguna memperbaiki sesuatu, misalnya menaruh DLL. */
    public static void restart() {
        stop();
        state = State.IDLE;
        problem = "";
        report = GpuReport.parse(null);
    }

    /** Dipanggil saat game ditutup. Frame yang masih sempat digambar sesudahnya memakai jalur Minecraft biasa. */
    public static void close() {
        stop();
        state = State.CLOSED;
    }

    private static void stop() {
        if (state == State.RUNNING) {
            NativeBridge.shutdown();
        }
        guard().disarm();
    }

    private static boolean fail(String reason) {
        state = State.FAILED;
        problem = reason;
        Raybridge.LOGGER.error("Raybridge tidak aktif: {}", reason);
        return false;
    }
}
