package id.fathi.raybridge.mixin;

import com.mojang.blaze3d.vertex.PoseStack;
import id.fathi.raybridge.render.FramePipeline;
import id.fathi.raybridge.render.WorldPass;
import net.minecraft.client.Camera;
import net.minecraft.client.renderer.GameRenderer;
import org.joml.Matrix4f;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

@Mixin(value = GameRenderer.class, priority = 1100)
public abstract class GameRendererMixin {

    @Inject(method = "renderLevel", at = @At("HEAD"))
    private void raybridge$beginLevel(float partialTick, long finishNanos, PoseStack pose, CallbackInfo ci) {
        FramePipeline.get().beginLevel();
    }

    @Inject(method = "renderLevel", at = @At("RETURN"))
    private void raybridge$endLevel(float partialTick, long finishNanos, PoseStack pose, CallbackInfo ci) {
        FramePipeline.get().endLevel(partialTick);
    }

    /** Jitter sub-piksel untuk DLSS. Dunia dan tangan sama-sama memakai proyeksi dari metode ini. */
    @Inject(method = "getProjectionMatrix", at = @At("RETURN"), cancellable = true)
    private void raybridge$jitterProjection(double fov, CallbackInfoReturnable<Matrix4f> cir) {
        if (WorldPass.scaled()) {
            cir.setReturnValue(FramePipeline.get().jitter(cir.getReturnValue()));
        }
    }

    /**
     * Setelah tangan/senjata selesai digambar dan sebelum efek layar (air, api), supaya hanya piksel tangan
     * yang ditandai. Titik ini dipilih, bukan tepat setelah renderHandsWithItems, karena Accelerated Rendering
     * baru menggambar tangannya sesudah metode itu selesai.
     */
    @Inject(method = "renderItemInHand", at = @At(value = "INVOKE",
            target = "Lnet/minecraft/client/renderer/ScreenEffectRenderer;renderScreenEffect(Lnet/minecraft/client/Minecraft;Lcom/mojang/blaze3d/vertex/PoseStack;)V"))
    private void raybridge$afterHand(PoseStack pose, Camera camera, float partialTick, CallbackInfo ci) {
        FramePipeline.get().captureHand();
    }
}
