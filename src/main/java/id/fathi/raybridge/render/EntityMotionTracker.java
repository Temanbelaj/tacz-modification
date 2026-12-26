package id.fathi.raybridge.render;

import it.unimi.dsi.fastutil.ints.Int2ObjectMap;
import it.unimi.dsi.fastutil.ints.Int2ObjectOpenHashMap;
import net.minecraft.client.Minecraft;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.util.Mth;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.phys.AABB;
import net.minecraft.world.phys.Vec3;

import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;

/**
 * Minecraft tidak menyimpan transform entity frame sebelumnya, jadi posisi render setiap entity dicatat
 * di sini. Perpindahannya dikirim sebagai kotak, dan shader memakainya untuk piksel yang memang milik entity.
 * Batasan: animasi anggota tubuh dan putaran belum terwakili, hanya perpindahan badannya.
 */
final class EntityMotionTracker {
    private static final double MAX_DISTANCE_SQR = 96.0 * 96.0;
    private static final double MIN_MOTION_SQR = 1e-8;
    private static final double TELEPORT_SQR = 16.0;
    private static final double INFLATE = 0.2;

    private record Moving(double distanceSqr, AABB box, double dx, double dy, double dz) {
    }

    private Int2ObjectMap<Vec3> previous = new Int2ObjectOpenHashMap<>();
    private Int2ObjectMap<Vec3> current = new Int2ObjectOpenHashMap<>();
    private final List<Moving> moving = new ArrayList<>();

    void reset() {
        previous.clear();
        current.clear();
    }

    void collect(Minecraft mc, ClientLevel level, Vec3 camera, float partialTick, FrameInput out) {
        Int2ObjectMap<Vec3> swap = previous;
        previous = current;
        current = swap;
        current.clear();
        moving.clear();
        out.clearBoxes();

        boolean firstPerson = mc.options.getCameraType().isFirstPerson();
        for (Entity entity : level.entitiesForRendering()) {
            if (firstPerson && entity == mc.getCameraEntity()) {
                continue;
            }
            Vec3 pos = new Vec3(Mth.lerp(partialTick, entity.xOld, entity.getX()),
                    Mth.lerp(partialTick, entity.yOld, entity.getY()), Mth.lerp(partialTick, entity.zOld, entity.getZ()));
            double distance = pos.distanceToSqr(camera);
            if (distance > MAX_DISTANCE_SQR) {
                continue;
            }
            current.put(entity.getId(), pos);
            Vec3 before = previous.get(entity.getId());
            if (before == null) {
                continue;
            }
            double moved = pos.distanceToSqr(before);
            if (moved < MIN_MOTION_SQR || moved > TELEPORT_SQR) {
                continue;
            }
            AABB box = entity.getBoundingBoxForCulling()
                    .move(pos.x - entity.getX() - camera.x, pos.y - entity.getY() - camera.y,
                            pos.z - entity.getZ() - camera.z)
                    .inflate(INFLATE);
            moving.add(new Moving(distance, box, pos.x - before.x, pos.y - before.y, pos.z - before.z));
        }
        moving.sort(Comparator.comparingDouble(Moving::distanceSqr));
        for (Moving m : moving) {
            AABB b = m.box();
            if (!out.addBox((float) b.minX, (float) b.minY, (float) b.minZ, (float) b.maxX, (float) b.maxY,
                    (float) b.maxZ, (float) m.dx(), (float) m.dy(), (float) m.dz())) {
                break;
            }
        }
    }
}
