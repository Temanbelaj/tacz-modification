package id.fathi.raybridge.config;

import id.fathi.raybridge.dlss.DlssMode;
import net.minecraftforge.common.ForgeConfigSpec;

/** Tersimpan di config/raybridge-client.toml. */
public final class RaybridgeConfig {
    public static final ForgeConfigSpec SPEC;

    public static final ForgeConfigSpec.BooleanValue DLSS_ENABLED;
    public static final ForgeConfigSpec.EnumValue<DlssMode> DLSS_MODE;
    public static final ForgeConfigSpec.DoubleValue MIP_BIAS_OFFSET;
    public static final ForgeConfigSpec.BooleanValue DYNAMIC_RESOLUTION;
    public static final ForgeConfigSpec.IntValue TARGET_FPS;

    public static final ForgeConfigSpec.BooleanValue RT_ENABLED;
    public static final ForgeConfigSpec.IntValue RT_RADIUS;
    public static final ForgeConfigSpec.DoubleValue RT_SHADOWS;
    public static final ForgeConfigSpec.DoubleValue RT_AO;
    public static final ForgeConfigSpec.DoubleValue RT_GI;
    public static final ForgeConfigSpec.DoubleValue RT_REFLECTIONS;
    public static final ForgeConfigSpec.DoubleValue RT_SUN_SIZE;
    public static final ForgeConfigSpec.DoubleValue RT_MESH_BUDGET_MS;
    public static final ForgeConfigSpec.IntValue RT_BUILDS_PER_FRAME;

    public static final ForgeConfigSpec.BooleanValue ALLOW_WITH_SHADERPACK;
    public static final ForgeConfigSpec.BooleanValue VULKAN_VALIDATION;
    public static final ForgeConfigSpec.BooleanValue CPU_SYNC;

    static {
        ForgeConfigSpec.Builder b = new ForgeConfigSpec.Builder();

        b.push("dlss");
        DLSS_ENABLED = b.comment("NVIDIA DLSS Super Resolution. Tombol cepat: F8.").define("enabled", false);
        DLSS_MODE = b.comment("Mode yang tidak disediakan DLSS untuk resolusi layar ini akan ditolak.")
                .defineEnum("mode", DlssMode.QUALITY);
        MIP_BIAS_OFFSET = b.comment(
                        "Tambahan pada mip bias anjuran NVIDIA: log2(render/layar) - 1.",
                        "Naikkan (maksimal 1.0) kalau tekstur jauh berkedip.")
                .defineInRange("mipBiasOffset", 0.0, 0.0, 1.0);
        DYNAMIC_RESOLUTION = b.comment("Eksperimental: ubah resolusi render mengikuti waktu frame.")
                .define("dynamicResolution", false);
        TARGET_FPS = b.comment("Target untuk resolusi dinamis.").defineInRange("targetFps", 60, 30, 240);
        b.pop();

        b.push("rayTracing");
        RT_ENABLED = b.comment("Ray tracing perangkat keras (VK_KHR_ray_query). Tombol cepat: F9.")
                .define("enabled", false);
        RT_RADIUS = b.comment("Radius dunia di struktur akselerasi, dalam chunk. Memengaruhi VRAM dan CPU.")
                .defineInRange("radiusChunks", 5, 2, 12);
        RT_SHADOWS = b.comment("Kekuatan bayangan matahari/bulan.").defineInRange("shadowStrength", 0.55, 0.0, 1.0);
        RT_AO = b.comment("Kekuatan ambient occlusion.").defineInRange("aoStrength", 0.8, 0.0, 1.0);
        RT_GI = b.comment("Kekuatan pantulan cahaya difus (global illumination, satu pantulan).")
                .defineInRange("giStrength", 0.6, 0.0, 2.0);
        RT_REFLECTIONS = b.comment("Kekuatan refleksi di permukaan air. 0 = mati.")
                .defineInRange("waterReflectionStrength", 1.0, 0.0, 1.0);
        RT_SUN_SIZE = b.comment("Radius sudut matahari (derajat). Makin besar, tepi bayangan makin lembut.")
                .defineInRange("sunAngularRadius", 0.8, 0.0, 5.0);
        RT_MESH_BUDGET_MS = b.comment("Waktu CPU maksimum per frame untuk membaca blok ke struktur akselerasi.")
                .defineInRange("meshBudgetMs", 1.5, 0.2, 10.0);
        RT_BUILDS_PER_FRAME = b.comment("Section maksimum yang dibangun GPU per frame. Turunkan kalau ada stutter.")
                .defineInRange("buildsPerFrame", 6, 1, 64);
        b.pop();

        b.push("advanced");
        ALLOW_WITH_SHADERPACK = b.comment(
                        "Eksperimental: izinkan DLSS saat shaderpack Oculus aktif. TAA shaderpack harus dimatikan.",
                        "Ray tracing mod ini tetap nonaktif karena pencahayaannya akan dobel.")
                .define("allowDlssWithShaderpack", false);
        VULKAN_VALIDATION = b.comment("Khusus pengembang: aktifkan Vulkan validation layer (sangat lambat).")
                .define("vulkanValidation", false);
        CPU_SYNC = b.comment("Khusus melacak masalah: sinkronisasi lewat CPU, bukan semaphore GPU.")
                .define("cpuSync", false);
        b.pop();
        SPEC = b.build();
    }

    private RaybridgeConfig() {
    }
}
