package id.fathi.raybridge.client;

import com.mojang.brigadier.CommandDispatcher;
import com.mojang.brigadier.arguments.IntegerArgumentType;
import id.fathi.raybridge.gpu.GpuCompatibilityChecker;
import id.fathi.raybridge.nativebridge.NativeRuntime;
import id.fathi.raybridge.render.FramePipeline;
import net.minecraft.client.Minecraft;
import net.minecraft.commands.CommandSourceStack;
import net.minecraft.commands.Commands;
import net.minecraft.network.chat.Component;

/** /raybridge status | benchmark [detik] | debug [mode] | reload */
final class RaybridgeCommands {
    private static final String[] DEBUG_VIEWS = {"mati", "motion", "depth", "normal", "ao", "matahari", "gi",
        "refleksi", "history"};

    private RaybridgeCommands() {
    }

    static void register(CommandDispatcher<CommandSourceStack> dispatcher) {
        var debug = Commands.literal("debug");
        for (int i = 0; i < DEBUG_VIEWS.length; i++) {
            int view = i;
            debug.then(Commands.literal(DEBUG_VIEWS[i]).executes(c -> {
                FramePipeline.get().setDebugView(view);
                say("Tampilan debug: " + DEBUG_VIEWS[view]);
                return 1;
            }));
        }
        dispatcher.register(Commands.literal("raybridge")
                .then(Commands.literal("status").executes(c -> {
                    GpuCompatibilityChecker.describe().forEach(RaybridgeCommands::say);
                    StatusText.lines().forEach(RaybridgeCommands::say);
                    return 1;
                }))
                .then(Commands.literal("benchmark")
                        .executes(c -> benchmark(30))
                        .then(Commands.argument("detik", IntegerArgumentType.integer(5, 600))
                                .executes(c -> benchmark(IntegerArgumentType.getInteger(c, "detik")))))
                .then(Commands.literal("reload").executes(c -> {
                    FramePipeline.get().invalidate();
                    NativeRuntime.restart();
                    say("Backend dimuat ulang. Nyalakan DLSS (F8) atau ray tracing (F9).");
                    return 1;
                }))
                .then(debug));
    }

    private static int benchmark(int seconds) {
        Benchmark.start(seconds);
        say("Mengukur " + seconds + " detik. Jangan membuka menu.");
        return 1;
    }

    private static void say(String text) {
        Minecraft mc = Minecraft.getInstance();
        if (mc.player != null) {
            mc.player.displayClientMessage(Component.literal(text), false);
        }
    }
}
