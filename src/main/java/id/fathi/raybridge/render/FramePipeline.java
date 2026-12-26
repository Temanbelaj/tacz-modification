package id.fathi.raybridge.render;

import com.mojang.blaze3d.pipeline.RenderTarget;
import com.mojang.blaze3d.pipeline.TextureTarget;
import id.fathi.raybridge.Raybridge;
import id.fathi.raybridge.compat.Compatibility;
import id.fathi.raybridge.compat.ShaderDepthVersion;
import id.fathi.raybridge.config.RaybridgeConfig;
import id.fathi.raybridge.dlss.DlssManager;
import id.fathi.raybridge.dlss.DlssMode;
import id.fathi.raybridge.dlss.DlssSizes;
import id.fathi.raybridge.gpu.GpuReport;
import id.fathi.raybridge.mixin.MinecraftAccessor;
import id.fathi.raybridge.nativebridge.NativeBridge;
import id.fathi.raybridge.nativebridge.NativeRuntime;
import id.fathi.raybridge.rt.RayTracingManager;
import net.minecraft.client.Minecraft;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.core.SectionPos;
import net.minecraft.network.chat.Component;
import net.minecraft.util.Mth;
import net.minecraft.world.phys.Vec3;
import net.minecraftforge.client.event.RenderLevelStageEvent;
import org.joml.Matrix4f;

/**
 * Mengatur satu frame dunia:
 * <ol>
 *   <li>target render utama ditukar dengan target beresolusi lebih kecil dan proyeksi diberi jitter,</li>
 *   <li>depth disalin sebelum entity, sesudah dunia, dan sesudah tangan,</li>
 *   <li>native menghitung motion vector, ray tracing, lalu DLSS,</li>
 *   <li>hasilnya digambar ke target asli sebelum GUI.</li>
 * </ol>
 */
public final class FramePipeline {
    private static final FramePipeline INSTANCE = new FramePipeline();
    private static final double CUT_DISTANCE_SQR = 12.0 * 12.0;

    private record TargetKey(int outputWidth, int outputHeight, boolean dlss, DlssMode mode, boolean dynamic,
                             boolean rayTracing) {
    }

    private final FrameInput input = new FrameInput();
    private final EntityMotionTracker entities = new EntityMotionTracker();
    private final DlssManager dlss = new DlssManager();
    private final Matrix4f view = new Matrix4f();
    private final Matrix4f projection = new Matrix4f();
    private final Matrix4f viewProjection = new Matrix4f();
    private final Matrix4f previousViewProjection = new Matrix4f();

    private TargetKey key;
    private TextureTarget lowRes;
    private RenderTarget mainTarget;
    private ClientLevel lastLevel;
    private Vec3 camera = Vec3.ZERO;
    private Vec3 previousCamera;
    private int renderWidth;
    private int renderHeight;
    private int frameIndex;
    private long lastFrameNanos;
    private double frameMs = 16.6;
    private boolean active;
    private boolean matricesReady;
    private boolean staticDepthReady;
    private boolean worldDepthReady;
    private int debugView;
    private boolean needsStencil;
    private String status = "nonaktif";
    private String failure = "";
    private String announced = "";

    private FramePipeline() {
    }

    public static FramePipeline get() {
        return INSTANCE;
    }

    // ---------------------------------------------------------------- awal frame

    public void beginLevel() {
        long now = System.nanoTime();
        frameMs = Mth.clamp((now - lastFrameNanos) / 1e6, 0.1, 250.0);
        lastFrameNanos = now;
        active = false;
        WorldPass.setScaled(false);

        Minecraft mc = Minecraft.getInstance();
        boolean wantDlss = RaybridgeConfig.DLSS_ENABLED.get();
        boolean wantRt = RaybridgeConfig.RT_ENABLED.get();
        if (!wantDlss && !wantRt) {
            announced = ""; // kegagalan yang sama boleh diumumkan lagi kalau pengguna mencoba ulang
            release(failure.isEmpty() ? "nonaktif" : failure);
            return;
        }
        if (mc.level == null || NativeRuntime.closed()) {
            return;
        }
        // Harus diperiksa sebelum backend dimulai, karena memulainya memasang penanda baru.
        if (NativeRuntime.guard().consumePreviousCrash()) {
            disable(mc, "sesi sebelumnya berhenti mendadak saat backend native berjalan, jadi DLSS dan ray tracing "
                    + "dimatikan dulu. Lihat raybridge/raybridge-native.log sebelum menyalakannya lagi");
            release(failure);
            return;
        }
        String blocked = Compatibility.blockReason(mc);
        if (blocked != null) {
            release("dijeda: " + blocked);
            announce(mc, status);
            return;
        }
        if (!NativeRuntime.ensureStarted()) {
            release("gagal: " + NativeRuntime.problem());
            announce(mc, status);
            return;
        }

        GpuReport report = NativeRuntime.report();
        RenderTarget main = mc.getMainRenderTarget();
        boolean useDlss = wantDlss && report.dlssAvailable();
        boolean useRt = wantRt && report.rayQueryAvailable() && !Compatibility.shaderPackActive();
        if (!useDlss && !useRt) {
            release(wantDlss ? "DLSS tidak tersedia: " + report.get("dlssReason")
                    : wantRt && report.rayQueryAvailable() ? "ray tracing dijeda karena shaderpack aktif"
                    : "ray tracing perangkat keras tidak tersedia di GPU ini");
            announce(mc, status);
            return;
        }
        if (!configure(mc, main, useDlss, useRt)) {
            return;
        }
        if (wantDlss && !useDlss) {
            announce(mc, "DLSS tidak tersedia: " + report.get("dlssReason"));
        }

        if (lastLevel != mc.level) {
            lastLevel = mc.level;
            previousCamera = null;
            entities.reset();
        }
        if (useDlss) {
            chooseRenderSize();
            dlss.jitter().advance();
            WorldPass.setScaled(true);
            lowRes.viewWidth = renderWidth;
            lowRes.viewHeight = renderHeight;
            mainTarget = main;
            ((MinecraftAccessor) mc).raybridge$setMainRenderTarget(lowRes);
            lowRes.bindWrite(true);
        } else {
            mainTarget = main;
        }
        matricesReady = false;
        staticDepthReady = false;
        worldDepthReady = false;
        active = true;
    }

    private boolean configure(Minecraft mc, RenderTarget main, boolean useDlss, boolean useRt) {
        // Oculus menggambar memakai ukuran penuh target, bukan viewport-nya. Dengan resolusi dinamis dunia hanya
        // akan mengisi sudut kiri bawah layar, jadi fitur itu dimatikan selama shaderpack aktif.
        boolean dynamic = RaybridgeConfig.DYNAMIC_RESOLUTION.get() && !Compatibility.shaderPackActive();
        TargetKey wanted = new TargetKey(main.width, main.height, useDlss, RaybridgeConfig.DLSS_MODE.get(), dynamic,
                useRt);
        // Scope TaCZ menyalakan stencil di target yang sedang aktif, jadi targetnya bisa punya stencil lebih dulu
        // daripada target asli. Pilihan itu diingat supaya tidak hilang setiap kali target dibuat ulang.
        needsStencil |= main.isStencilEnabled() || lowRes != null && lowRes.isStencilEnabled();
        if (wanted.equals(key) && (lowRes == null || !needsStencil || lowRes.isStencilEnabled())) {
            return true;
        }
        int width = main.width;
        int height = main.height;
        if (useDlss) {
            DlssSizes sizes = dlss.select(main.width, main.height, wanted.mode(), wanted.dynamic());
            if (sizes == null) {
                release("mode DLSS " + wanted.mode().label() + " tidak tersedia untuk " + width + "x" + height);
                announce(mc, status);
                return false;
            }
            width = dlss.allocationWidth();
            height = dlss.allocationHeight();
        }
        NativeRuntime.guard().arm();
        String error = NativeBridge.configure(width, height, main.width, main.height, wanted.mode().nativeId(),
                (useDlss ? NativeBridge.CONFIGURE_DLSS : 0) | (useRt ? NativeBridge.CONFIGURE_RAY_TRACING : 0));
        if (error != null) {
            fail(mc, error);
            return false;
        }
        ShaderDepthVersion.remember(main);
        destroyLowRes();
        if (useDlss) {
            lowRes = new TextureTarget(width, height, true, Minecraft.ON_OSX);
            if (needsStencil) {
                lowRes.enableStencil();
            }
            ShaderDepthVersion.makeUnique(lowRes, width, height, Minecraft.ON_OSX);
            lowRes.setClearColor(0.0F, 0.0F, 0.0F, 0.0F);
        }
        main.bindWrite(true); // membuat target baru melepas framebuffer yang sedang terpasang
        renderWidth = width;
        renderHeight = height;
        previousCamera = null;
        failure = "";
        key = wanted;
        status = (useDlss ? "DLSS " + wanted.mode().label() + (wanted.dynamic() ? " dinamis maks " : " ") + width + "x"
                + height + " -> " + main.width + "x"
                + main.height : "resolusi asli") + (useRt ? " + ray tracing" : "");
        announced = "";
        RayTracingManager.get().setActive(useRt);
        Raybridge.LOGGER.info("Pipeline: {}", status);
        return true;
    }

    private void chooseRenderSize() {
        int[] size = dlss.renderSize(frameMs, RaybridgeConfig.TARGET_FPS.get());
        renderWidth = size[0];
        renderHeight = size[1];
        dlss.jitter().configure(renderWidth, key.outputWidth());
        MipBias.apply(MipBias.recommended(renderWidth, key.outputWidth(), RaybridgeConfig.MIP_BIAS_OFFSET.get()));
    }

    // ---------------------------------------------------------------- selama frame

    public Matrix4f jitter(Matrix4f original) {
        return FrameInput.jitterProjection(original, dlss.jitter().x(), dlss.jitter().y(), renderWidth, renderHeight);
    }

    public void onStage(RenderLevelStageEvent event) {
        if (!active) {
            return;
        }
        RenderLevelStageEvent.Stage stage = event.getStage();
        if (stage == RenderLevelStageEvent.Stage.AFTER_CUTOUT_BLOCKS) {
            staticDepthReady = capture(NativeBridge.DEPTH_STATIC);
        } else if (stage == RenderLevelStageEvent.Stage.AFTER_WEATHER) {
            // Di tahap ini pose berisi rotasi kamera; di AFTER_LEVEL tidak.
            view.set(event.getPoseStack().last().pose());
            projection.set(event.getProjectionMatrix());
            camera = event.getCamera().getPosition();
            matricesReady = true;
        } else if (stage == RenderLevelStageEvent.Stage.AFTER_LEVEL) {
            worldDepthReady = capture(NativeBridge.DEPTH_WORLD);
        }
    }

    public void captureHand() {
        if (active && worldDepthReady) {
            capture(NativeBridge.DEPTH_HAND);
        }
    }

    private boolean capture(int stage) {
        RenderTarget source = lowRes != null ? lowRes : mainTarget;
        String error = NativeBridge.captureDepth(stage, source.getDepthTextureId(), renderWidth, renderHeight);
        if (error != null) {
            fail(Minecraft.getInstance(), error);
            return false;
        }
        return true;
    }

    // ---------------------------------------------------------------- akhir frame

    public void endLevel(float partialTick) {
        Minecraft mc = Minecraft.getInstance();
        WorldPass.setScaled(false);
        if (mainTarget == null) {
            return;
        }
        RenderTarget main = mainTarget;
        mainTarget = null;
        if (lowRes != null) {
            ((MinecraftAccessor) mc).raybridge$setMainRenderTarget(main);
        }
        boolean drawn = false;
        if (active && matricesReady && worldDepthReady && mc.level != null) {
            active = false;
            RenderTarget source = lowRes != null ? lowRes : main;
            fillInput(mc, mc.level, partialTick);
            String error = NativeBridge.renderFrame(source.getColorTextureId(), renderWidth, renderHeight,
                    main.frameBufferId, input.buffer(), RaybridgeConfig.RT_BUILDS_PER_FRAME.get());
            if (error == null) {
                drawn = true;
                NativeRuntime.guard().frameSucceeded();
                previousViewProjection.set(viewProjection);
                previousCamera = camera;
            } else {
                fail(mc, error);
            }
        }
        active = false;
        if (!drawn && lowRes != null) {
            // Frame ini gagal: tampilkan gambar resolusi rendah apa adanya supaya layar tidak hitam.
            main.bindWrite(true);
            lowRes.blitToScreen(main.width, main.height, true);
        }
        main.bindWrite(true);
    }

    private void fillInput(Minecraft mc, ClientLevel level, float partialTick) {
        float jx = key.dlss() ? dlss.jitter().x() : 0.0F;
        float jy = key.dlss() ? dlss.jitter().y() : 0.0F;
        boolean cut = previousCamera == null || previousCamera.distanceToSqr(camera) > CUT_DISTANCE_SQR;
        input.matrices(view, projection, cut ? null : previousViewProjection, jx, jy, renderWidth, renderHeight,
                viewProjection);
        SectionPos anchor = SectionPos.of(camera);
        Vec3 before = cut ? camera : previousCamera;
        input.camera(camera.x - before.x, camera.y - before.y, camera.z - before.z, camera.x - anchor.minBlockX(),
                camera.y - anchor.minBlockY(), camera.z - anchor.minBlockZ(), anchor.x(), anchor.y(), anchor.z());
        SkyLighting.write(level, camera, partialTick,
                (float) Math.toRadians(RaybridgeConfig.RT_SUN_SIZE.get()), input);
        input.rayTracing(2.5F, RaybridgeConfig.RT_AO.get().floatValue(), RaybridgeConfig.RT_GI.get().floatValue(),
                RaybridgeConfig.RT_SHADOWS.get().floatValue(), 32.0F, RaybridgeConfig.RT_REFLECTIONS.get().floatValue(),
                (level.getGameTime() % 24000L + partialTick) / 20.0F);
        input.lightmap(level.getSkyDarken(partialTick), Mth.clamp(mc.options.gamma().get().floatValue(), 0.0F, 1.0F));
        entities.collect(mc, level, camera, partialTick, input);
        int flags = staticDepthReady ? FrameInput.FLAG_STATIC_DEPTH : 0;
        if (Compatibility.shaderPackActive()) {
            flags |= FrameInput.FLAG_SHADER_HAND;
        }
        if (key.rayTracing()) {
            RayTracingManager.get().update(level, camera);
            flags |= FrameInput.FLAG_RAY_TRACING;
            if (RaybridgeConfig.RT_REFLECTIONS.get() > 0.0) {
                flags |= FrameInput.FLAG_REFLECTIONS;
            }
        }
        input.frame(frameIndex++ & 0xFFFFFF, jx, jy, (float) frameMs, flags, cut, debugView);
    }

    // ---------------------------------------------------------------- status dan pembersihan

    /** Mematikan pipeline dan mengembalikan semua yang diubah di Minecraft. */
    private void release(String newStatus) {
        status = newStatus;
        if (key == null) {
            return;
        }
        key = null;
        destroyLowRes();
        MipBias.apply(0.0F);
        RayTracingManager.get().setActive(false);
        if (NativeRuntime.running()) {
            NativeBridge.releaseTargets();
        }
        Minecraft.getInstance().getMainRenderTarget().bindWrite(true);
    }

    private void fail(Minecraft mc, String error) {
        disable(mc, "gagal: " + error);
    }

    /** Mematikan kedua fitur di pengaturan; alasannya tetap terlihat sampai pengguna menyalakannya lagi. */
    private void disable(Minecraft mc, String reason) {
        active = false;
        WorldPass.setScaled(false);
        Raybridge.LOGGER.error("Raybridge dimatikan: {}", reason);
        RaybridgeConfig.DLSS_ENABLED.set(false);
        RaybridgeConfig.RT_ENABLED.set(false);
        failure = reason;
        status = reason;
        announce(mc, reason);
    }

    private void announce(Minecraft mc, String message) {
        if (!message.equals(announced) && mc.player != null) {
            announced = message;
            mc.player.displayClientMessage(Component.literal("[Raybridge] " + message), false);
        }
    }

    private void destroyLowRes() {
        if (lowRes != null) {
            ShaderDepthVersion.remember(lowRes);
            lowRes.destroyBuffers();
            lowRes = null;
        }
    }

    /** Dipanggil saat game ditutup, selagi konteks OpenGL masih ada. */
    public void close() {
        release("ditutup");
        NativeRuntime.close();
    }

    /** Dipanggil setelah pengaturan yang memengaruhi target berubah atau backend dimulai ulang. */
    public void invalidate() {
        release("memuat ulang");
        failure = "";
        announced = "";
        previousCamera = null;
    }

    /** Target sedang dibuat dan dipakai, bukan nonaktif atau dijeda. */
    public boolean configured() {
        return key != null;
    }

    public String status() {
        return status;
    }

    public DlssManager dlss() {
        return dlss;
    }

    public int debugView() {
        return debugView;
    }

    public void setDebugView(int view) {
        debugView = view;
    }

    public double frameMs() {
        return frameMs;
    }
}
