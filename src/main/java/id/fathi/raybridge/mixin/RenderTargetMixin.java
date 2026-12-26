package id.fathi.raybridge.mixin;

import com.mojang.blaze3d.pipeline.RenderTarget;
import id.fathi.raybridge.render.WorldPass;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.ModifyVariable;

/**
 * Minecraft menganggap semua target seukuran layar, jadi sering mengganti target tanpa mengatur viewport,
 * misalnya untuk garis luar entity bercahaya. Selama dunia digambar pada resolusi DLSS ukurannya berbeda,
 * sehingga viewport harus selalu mengikuti target yang dipasang.
 */
@Mixin(RenderTarget.class)
public abstract class RenderTargetMixin {

    @ModifyVariable(method = "bindWrite", at = @At("HEAD"), argsOnly = true)
    private boolean raybridge$matchViewport(boolean setViewport) {
        return setViewport || WorldPass.scaled();
    }
}
