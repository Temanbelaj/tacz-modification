package id.fathi.raybridge.render;

import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.core.BlockPos;
import net.minecraft.world.level.LightLayer;
import net.minecraft.world.phys.Vec3;

/** Arah dan warna matahari/bulan serta langit, diambil dari dunia Minecraft. */
final class SkyLighting {
    private SkyLighting() {
    }

    static void write(ClientLevel level, Vec3 camera, float partialTick, float sunRadius, FrameInput out) {
        boolean sky = level.dimensionType().hasSkyLight();
        float angle = level.getSunAngle(partialTick);
        // Sudut 0 = tengah hari; matahari terbenam di barat (-X).
        float x = (float) -Math.sin(angle);
        float y = (float) Math.cos(angle);
        float day = smoothstep(-0.04F, 0.18F, y);
        float intensity = 0.0F;
        float r = 1.0F;
        float g = 1.0F;
        float b = 1.0F;
        if (sky && day > 0.0F) {
            intensity = day;
            float warm = 1.0F - smoothstep(0.0F, 0.45F, y);
            g = 0.95F - 0.35F * warm;
            b = 0.88F - 0.60F * warm;
        } else if (sky) {
            x = -x;
            y = -y;
            // Fase 0 = purnama, 4 = bulan baru; sama dengan tabel kecerahan bulan Minecraft.
            float moon = Math.abs(level.dimensionType().moonPhase(level.getDayTime()) - 4) / 4.0F;
            intensity = 0.12F * moon * smoothstep(0.04F, 0.2F, y);
            r = 0.55F;
            g = 0.68F;
        }
        intensity *= 1.0F - 0.85F * level.getRainLevel(partialTick);
        out.sun(x, Math.max(y, 0.02F), 0.0F, intensity, r, g, b, sunRadius);

        Vec3 color = level.getSkyColor(camera, partialTick);
        float cameraSky = sky ? level.getBrightness(LightLayer.SKY, BlockPos.containing(camera)) / 15.0F : 0.0F;
        out.sky(linear(color.x), linear(color.y), linear(color.z), cameraSky);
    }

    private static float linear(double c) {
        return (float) Math.pow(Math.max(0.0, c), 2.2);
    }

    private static float smoothstep(float a, float b, float v) {
        float t = Math.max(0.0F, Math.min(1.0F, (v - a) / (b - a)));
        return t * t * (3.0F - 2.0F * t);
    }
}
