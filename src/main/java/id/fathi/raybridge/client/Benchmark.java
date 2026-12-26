package id.fathi.raybridge.client;

import id.fathi.raybridge.Raybridge;
import id.fathi.raybridge.nativebridge.NativeBridge;
import id.fathi.raybridge.nativebridge.NativeRuntime;
import id.fathi.raybridge.render.FramePipeline;
import id.fathi.raybridge.render.FrameStats;
import net.minecraft.client.Minecraft;
import net.minecraft.network.chat.Component;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.time.LocalDateTime;
import java.time.temporal.ChronoUnit;
import java.util.Locale;

/** Mengukur frametime selama beberapa detik dan menambahkannya ke raybridge/benchmark.csv. */
final class Benchmark {
    private static final FrameStats STATS = new FrameStats();
    private static final double[] GPU_SUM = new double[6];
    private static long lastFrame;
    private static long endsAt;
    private static boolean running;

    private Benchmark() {
    }

    static void start(int seconds) {
        STATS.clear();
        java.util.Arrays.fill(GPU_SUM, 0.0);
        lastFrame = 0L;
        endsAt = System.nanoTime() + seconds * 1_000_000_000L;
        running = true;
    }

    static void onFrame() {
        if (!running) {
            return;
        }
        long now = System.nanoTime();
        if (lastFrame != 0L) {
            STATS.add(now - lastFrame);
            if (NativeRuntime.running()) {
                double[] s = NativeBridge.stats();
                for (int i = 0; i < GPU_SUM.length; i++) {
                    GPU_SUM[i] += s[i];
                }
            }
        }
        lastFrame = now;
        if (now >= endsAt) {
            running = false;
            finish();
        }
    }

    private static void finish() {
        Minecraft mc = Minecraft.getInstance();
        FrameStats.Summary r = STATS.summarize();
        if (r.frames() == 0 || mc.player == null) {
            return;
        }
        double[] s = NativeRuntime.running() ? NativeBridge.stats() : new double[12];
        StringBuilder gpu = new StringBuilder();
        for (double sum : GPU_SUM) {
            gpu.append(String.format(Locale.ROOT, ",%.3f", sum / r.frames()));
        }
        String row = LocalDateTime.now().truncatedTo(ChronoUnit.SECONDS) + ",\"" + FramePipeline.get().status() + "\","
                + mc.options.getEffectiveRenderDistance() + "," + r.csv() + gpu
                + String.format(Locale.ROOT, ",%.0f,%.0f%n", s[10] / 1048576.0, s[11] / 1048576.0);
        Path file = NativeRuntime.directory().resolve("benchmark.csv");
        try {
            Files.createDirectories(file.getParent());
            if (!Files.exists(file)) {
                Files.writeString(file, "waktu,pipeline,render_distance," + FrameStats.Summary.CSV_HEADER
                        + ",gpu_scene_ms,gpu_motion_ms,gpu_trace_ms,gpu_denoise_ms,gpu_gabung_ms,gpu_dlss_ms,"
                        + "vram_mod_mb,vram_dlss_mb" + System.lineSeparator());
            }
            Files.writeString(file, row, StandardOpenOption.APPEND);
        } catch (IOException e) {
            Raybridge.LOGGER.error("benchmark.csv tidak bisa ditulis", e);
        }
        mc.player.displayClientMessage(Component.literal(String.format(Locale.ROOT,
                "[Raybridge] %s | rata-rata %.1f FPS | 1%% terendah %.1f FPS | p99 %.2f ms | stutter %d",
                FramePipeline.get().status(), r.averageFps(), r.onePercentLowFps(), r.p99Ms(), r.stutters())), false);
    }
}
