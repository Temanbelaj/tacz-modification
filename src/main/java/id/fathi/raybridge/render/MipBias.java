package id.fathi.raybridge.render;

import com.mojang.blaze3d.systems.RenderSystem;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.texture.TextureAtlas;
import net.minecraft.world.inventory.InventoryMenu;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL14;

/** DLSS memerlukan mip bias negatif supaya tekstur blok diambil setajam resolusi layar. */
public final class MipBias {
    private static float applied;

    private MipBias() {
    }

    static float recommended(int renderWidth, int outputWidth, double offset) {
        double ratio = (double) renderWidth / outputWidth;
        return (float) Math.min(0.0, Math.log(ratio) / Math.log(2.0) - 1.0 + offset);
    }

    static void apply(float bias) {
        if (bias == applied) {
            return;
        }
        RenderSystem.assertOnRenderThread();
        TextureAtlas atlas = Minecraft.getInstance().getModelManager().getAtlas(InventoryMenu.BLOCK_ATLAS);
        int previous = GL11.glGetInteger(GL11.GL_TEXTURE_BINDING_2D);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, atlas.getId());
        GL11.glTexParameterf(GL11.GL_TEXTURE_2D, GL14.GL_TEXTURE_LOD_BIAS, bias);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, previous);
        applied = bias;
    }

    /** Memuat ulang resource pack mengembalikan bias atlas ke 0. */
    public static void onAtlasReloaded() {
        applied = 0.0F;
    }
}
