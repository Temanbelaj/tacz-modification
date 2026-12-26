package id.fathi.raybridge;

import com.mojang.logging.LogUtils;
import id.fathi.raybridge.client.ClientSetup;
import id.fathi.raybridge.config.RaybridgeConfig;
import net.minecraftforge.api.distmarker.Dist;
import net.minecraftforge.fml.common.Mod;
import net.minecraftforge.fml.config.ModConfig;
import net.minecraftforge.fml.javafmlmod.FMLJavaModLoadingContext;
import net.minecraftforge.fml.loading.FMLEnvironment;
import org.slf4j.Logger;

/** Kelas utama. Semua kerja ada di sisi client; di server mod ini tidak melakukan apa pun. */
@Mod(Raybridge.MOD_ID)
public final class Raybridge {
    public static final String MOD_ID = "raybridge";
    public static final Logger LOGGER = LogUtils.getLogger();

    public Raybridge(FMLJavaModLoadingContext context) {
        context.registerConfig(ModConfig.Type.CLIENT, RaybridgeConfig.SPEC);
        if (FMLEnvironment.dist == Dist.CLIENT) {
            ClientSetup.register(context);
        }
    }
}
