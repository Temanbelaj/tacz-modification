package id.fathi.raybridge.client;

import com.mojang.blaze3d.platform.InputConstants;
import id.fathi.raybridge.client.gui.RaybridgeConfigScreen;
import id.fathi.raybridge.render.MipBias;
import id.fathi.raybridge.rt.RayTracingManager;
import net.minecraft.client.KeyMapping;
import net.minecraft.world.inventory.InventoryMenu;
import net.minecraftforge.client.ConfigScreenHandler;
import net.minecraftforge.client.event.RegisterKeyMappingsEvent;
import net.minecraftforge.client.event.TextureStitchEvent;
import net.minecraftforge.common.MinecraftForge;
import net.minecraftforge.eventbus.api.IEventBus;
import net.minecraftforge.fml.javafmlmod.FMLJavaModLoadingContext;
import org.lwjgl.glfw.GLFW;

/** Pendaftaran sisi client: tombol, menu konfigurasi, dan event. */
public final class ClientSetup {
    private static final String CATEGORY = "key.categories.raybridge";

    public static final KeyMapping TOGGLE_DLSS =
            new KeyMapping("key.raybridge.toggle_dlss", InputConstants.Type.KEYSYM, GLFW.GLFW_KEY_F8, CATEGORY);
    public static final KeyMapping TOGGLE_RT =
            new KeyMapping("key.raybridge.toggle_rt", InputConstants.Type.KEYSYM, GLFW.GLFW_KEY_F9, CATEGORY);

    private ClientSetup() {
    }

    public static void register(FMLJavaModLoadingContext context) {
        IEventBus modBus = context.getModEventBus();
        modBus.addListener(ClientSetup::registerKeys);
        modBus.addListener(ClientSetup::atlasStitched);
        MinecraftForge.EVENT_BUS.register(ClientEvents.class);
        context.registerExtensionPoint(ConfigScreenHandler.ConfigScreenFactory.class,
                () -> new ConfigScreenHandler.ConfigScreenFactory((mc, parent) -> new RaybridgeConfigScreen(parent)));
    }

    private static void registerKeys(RegisterKeyMappingsEvent event) {
        event.register(TOGGLE_DLSS);
        event.register(TOGGLE_RT);
    }

    private static void atlasStitched(TextureStitchEvent.Post event) {
        if (event.getAtlas().location().equals(InventoryMenu.BLOCK_ATLAS)) {
            MipBias.onAtlasReloaded();
            RayTracingManager.get().texturesReloaded();
        }
    }
}
