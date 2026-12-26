package id.fathi.raybridge.compat;

import id.fathi.raybridge.config.RaybridgeConfig;
import net.minecraft.client.GraphicsStatus;
import net.minecraft.client.Minecraft;
import net.minecraftforge.fml.ModList;

import java.lang.reflect.Method;
import java.util.Map;

/** Keadaan yang membuat pipeline ini tidak boleh berjalan. */
public final class Compatibility {
    private static final String REPLACES_RENDERER = "yang juga mengganti renderer atau resolusi dunia";
    private static final String RENDERS_TWICE = "yang menggambar dunia lebih dari sekali per frame";
    private static final Map<String, String> CONFLICTS = Map.of(
            "radiance", REPLACES_RENDERER,
            "super_resolution", REPLACES_RENDERER,
            "resolutioncontrol", REPLACES_RENDERER,
            "renderscale", REPLACES_RENDERER,
            "vulkanmod", REPLACES_RENDERER,
            "vivecraft", RENDERS_TWICE,
            "immersive_portals", RENDERS_TWICE);

    private static Method shaderPackInUse;
    private static Object irisApi;
    private static boolean irisChecked;

    private Compatibility() {
    }

    /** @return alasan berhenti, atau null kalau aman */
    public static String blockReason(Minecraft mc) {
        for (Map.Entry<String, String> conflict : CONFLICTS.entrySet()) {
            if (ModList.get().isLoaded(conflict.getKey())) {
                return "bentrok dengan mod " + conflict.getKey() + ", " + conflict.getValue();
            }
        }
        if (mc.options.graphicsMode().get() == GraphicsStatus.FABULOUS) {
            return "mode grafis Fabulous tidak didukung; ubah Graphics ke Fancy";
        }
        if (shaderPackActive() && !RaybridgeConfig.ALLOW_WITH_SHADERPACK.get()) {
            return "shaderpack Oculus sedang aktif";
        }
        return null;
    }

    public static boolean shaderPackActive() {
        if (!irisChecked) {
            irisChecked = true;
            try {
                Class<?> api = Class.forName("net.irisshaders.iris.api.v0.IrisApi");
                irisApi = api.getMethod("getInstance").invoke(null);
                shaderPackInUse = api.getMethod("isShaderPackInUse");
            } catch (ReflectiveOperationException | LinkageError e) {
                irisApi = null; // Oculus tidak terpasang
            }
        }
        if (irisApi == null || shaderPackInUse == null) {
            return false;
        }
        try {
            return (Boolean) shaderPackInUse.invoke(irisApi);
        } catch (ReflectiveOperationException e) {
            return false;
        }
    }
}
