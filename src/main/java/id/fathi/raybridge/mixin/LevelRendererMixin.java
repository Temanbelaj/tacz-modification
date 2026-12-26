package id.fathi.raybridge.mixin;

import id.fathi.raybridge.rt.RayTracingManager;
import net.minecraft.client.renderer.LevelRenderer;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Setiap perubahan blok atau cahaya melewati metode ini, juga ketika Embeddium menggantikan isinya. */
@Mixin(LevelRenderer.class)
public abstract class LevelRendererMixin {

    @Inject(method = "setSectionDirty(IIIZ)V", at = @At("HEAD"))
    private void raybridge$sectionDirty(int x, int y, int z, boolean important, CallbackInfo ci) {
        RayTracingManager.get().markDirty(x, y, z);
    }
}
