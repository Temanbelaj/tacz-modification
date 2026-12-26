package id.fathi.raybridge.client;

import com.mojang.blaze3d.systems.RenderSystem;
import id.fathi.raybridge.config.RaybridgeConfig;
import id.fathi.raybridge.nativebridge.NativeRuntime;
import id.fathi.raybridge.render.FramePipeline;
import id.fathi.raybridge.rt.RayTracingManager;
import net.minecraft.client.Minecraft;
import net.minecraft.network.chat.Component;
import net.minecraft.world.level.chunk.ChunkAccess;
import net.minecraftforge.client.event.CustomizeGuiOverlayEvent;
import net.minecraftforge.client.event.RegisterClientCommandsEvent;
import net.minecraftforge.client.event.RenderLevelStageEvent;
import net.minecraftforge.common.ForgeConfigSpec;
import net.minecraftforge.event.GameShuttingDownEvent;
import net.minecraftforge.event.TickEvent;
import net.minecraftforge.event.level.ChunkEvent;
import net.minecraftforge.eventbus.api.EventPriority;
import net.minecraftforge.eventbus.api.SubscribeEvent;

/** Event di bus utama Forge. */
public final class ClientEvents {
    private ClientEvents() {
    }

    /** Prioritas terendah, supaya yang digambar mod lain di tahap yang sama ikut tersalin. */
    @SubscribeEvent(priority = EventPriority.LOWEST)
    public static void onRenderStage(RenderLevelStageEvent event) {
        FramePipeline.get().onStage(event);
    }

    @SubscribeEvent
    public static void onClientTick(TickEvent.ClientTickEvent event) {
        Minecraft mc = Minecraft.getInstance();
        if (event.phase != TickEvent.Phase.END || mc.player == null) {
            return;
        }
        while (ClientSetup.TOGGLE_DLSS.consumeClick()) {
            toggle(mc, RaybridgeConfig.DLSS_ENABLED, "DLSS");
        }
        while (ClientSetup.TOGGLE_RT.consumeClick()) {
            toggle(mc, RaybridgeConfig.RT_ENABLED, "Ray tracing");
        }
    }

    private static void toggle(Minecraft mc, ForgeConfigSpec.BooleanValue option, String name) {
        boolean on = !option.get();
        option.set(on);
        mc.player.displayClientMessage(Component.literal(name + (on ? " dinyalakan" : " dimatikan")), true);
    }

    @SubscribeEvent
    public static void onRenderTick(TickEvent.RenderTickEvent event) {
        if (event.phase == TickEvent.Phase.END) {
            Benchmark.onFrame();
        }
    }

    @SubscribeEvent
    public static void onDebugText(CustomizeGuiOverlayEvent.DebugText event) {
        if (Minecraft.getInstance().options.renderDebug) {
            event.getRight().add("");
            event.getRight().addAll(StatusText.lines());
        }
    }

    @SubscribeEvent
    public static void onChunkLoad(ChunkEvent.Load event) {
        if (event.getLevel().isClientSide()) {
            ChunkAccess chunk = event.getChunk();
            RayTracingManager.get().chunkLoaded(chunk.getPos().x, chunk.getPos().z);
        }
    }

    @SubscribeEvent
    public static void onChunkUnload(ChunkEvent.Unload event) {
        if (event.getLevel().isClientSide()) {
            ChunkAccess chunk = event.getChunk();
            RayTracingManager.get().chunkUnloaded(chunk.getPos().x, chunk.getPos().z);
        }
    }

    @SubscribeEvent
    public static void onCommands(RegisterClientCommandsEvent event) {
        RaybridgeCommands.register(event.getDispatcher());
    }

    @SubscribeEvent
    public static void onShutdown(GameShuttingDownEvent event) {
        if (RenderSystem.isOnRenderThread()) {
            FramePipeline.get().close();
        }
    }
}
