package id.fathi.raybridge.rt;

import com.mojang.blaze3d.systems.RenderSystem;
import id.fathi.raybridge.Raybridge;
import id.fathi.raybridge.config.RaybridgeConfig;
import id.fathi.raybridge.nativebridge.NativeBridge;
import id.fathi.raybridge.nativebridge.NativeRuntime;
import it.unimi.dsi.fastutil.longs.LongIterator;
import it.unimi.dsi.fastutil.longs.LongOpenHashSet;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.core.SectionPos;
import net.minecraft.world.level.chunk.ChunkStatus;
import net.minecraft.world.level.chunk.LevelChunk;
import net.minecraft.world.phys.Vec3;

/**
 * Menjaga salinan dunia di sekitar pemain di dalam struktur akselerasi GPU. Pembacaan blok dibatasi
 * anggaran waktu per frame supaya memuat dunia tidak menyebabkan stutter.
 */
public final class RayTracingManager {
    private static final RayTracingManager INSTANCE = new RayTracingManager();
    private static final int VERTICAL_RADIUS = 4;

    private final LongOpenHashSet queued = new LongOpenHashSet();
    private final LongOpenHashSet known = new LongOpenHashSet();
    private final SectionMesher mesher = new SectionMesher();
    private final QuadBuffer quads = new QuadBuffer();
    private ClientLevel level;
    private SectionPos center;
    private int radius;
    private boolean active;

    private RayTracingManager() {
    }

    public static RayTracingManager get() {
        return INSTANCE;
    }

    public void setActive(boolean value) {
        if (active != value) {
            active = value;
            reset();
        }
    }

    private void reset() {
        queued.clear();
        known.clear();
        center = null;
        if (NativeRuntime.running()) {
            NativeBridge.clearScene();
        }
    }

    /** Atlas balok dimuat ulang (ganti resource pack): semua section dibaca lagi dengan warna baru. */
    public void texturesReloaded() {
        mesher.clearColors();
        LongIterator it = known.iterator();
        while (it.hasNext()) {
            queued.add(it.nextLong());
        }
    }

    /** Blok atau cahaya di section ini berubah. */
    public void markDirty(int x, int y, int z) {
        if (active && RenderSystem.isOnRenderThread() && inRange(x, y, z)) {
            queued.add(SectionPos.asLong(x, y, z));
        }
    }

    public void chunkLoaded(int chunkX, int chunkZ) {
        if (!active || center == null) {
            return;
        }
        // Sisi di perbatasan chunk tetangga bergantung pada chunk yang baru datang.
        for (int dz = -1; dz <= 1; dz++) {
            for (int dx = -1; dx <= 1; dx++) {
                if (dx == 0 || dz == 0) {
                    queueColumn(chunkX + dx, chunkZ + dz, dx == 0 && dz == 0);
                }
            }
        }
    }

    public void chunkUnloaded(int chunkX, int chunkZ) {
        if (!active || center == null) {
            return;
        }
        for (int y = center.y() - VERTICAL_RADIUS - 2; y <= center.y() + VERTICAL_RADIUS + 2; y++) {
            drop(SectionPos.asLong(chunkX, y, chunkZ));
        }
    }

    private void queueColumn(int x, int z, boolean evenIfUnknown) {
        for (int y = center.y() - VERTICAL_RADIUS; y <= center.y() + VERTICAL_RADIUS; y++) {
            long key = SectionPos.asLong(x, y, z);
            if (inRange(x, y, z) && (evenIfUnknown || known.contains(key))) {
                queued.add(key);
            }
        }
    }

    private boolean inRange(int x, int y, int z) {
        return center != null && Math.abs(x - center.x()) <= radius && Math.abs(z - center.z()) <= radius
                && Math.abs(y - center.y()) <= VERTICAL_RADIUS;
    }

    /** Dipanggil sekali per frame dari Render thread. */
    public void update(ClientLevel current, Vec3 camera) {
        if (!active) {
            return;
        }
        int wantedRadius = RaybridgeConfig.RT_RADIUS.get();
        if (level != current || radius != wantedRadius) {
            level = current;
            radius = wantedRadius;
            reset();
        }
        SectionPos now = SectionPos.of(camera);
        if (!now.equals(center)) {
            center = now;
            refreshRange();
        }
        long deadline = System.nanoTime() + (long) (RaybridgeConfig.RT_MESH_BUDGET_MS.get() * 1e6);
        while (!queued.isEmpty() && System.nanoTime() < deadline) {
            long key = nearest();
            queued.remove(key);
            mesh(key);
        }
    }

    private void refreshRange() {
        LongIterator it = known.iterator();
        while (it.hasNext()) {
            long key = it.nextLong();
            // Sedikit histeresis supaya berjalan di batas section tidak membangun ulang terus.
            if (Math.abs(SectionPos.x(key) - center.x()) > radius + 1 || Math.abs(SectionPos.z(key) - center.z()) > radius + 1
                    || Math.abs(SectionPos.y(key) - center.y()) > VERTICAL_RADIUS + 1) {
                NativeBridge.removeSection(SectionPos.x(key), SectionPos.y(key), SectionPos.z(key));
                it.remove();
            }
        }
        LongIterator waiting = queued.iterator();
        while (waiting.hasNext()) {
            long key = waiting.nextLong();
            if (!inRange(SectionPos.x(key), SectionPos.y(key), SectionPos.z(key))) {
                waiting.remove();
            }
        }
        for (int z = center.z() - radius; z <= center.z() + radius; z++) {
            for (int x = center.x() - radius; x <= center.x() + radius; x++) {
                for (int y = center.y() - VERTICAL_RADIUS; y <= center.y() + VERTICAL_RADIUS; y++) {
                    long key = SectionPos.asLong(x, y, z);
                    if (!known.contains(key)) {
                        queued.add(key);
                    }
                }
            }
        }
    }

    private long nearest() {
        long best = 0L;
        long bestDistance = Long.MAX_VALUE;
        LongIterator it = queued.iterator();
        while (it.hasNext()) {
            long key = it.nextLong();
            long dx = SectionPos.x(key) - center.x();
            long dy = SectionPos.y(key) - center.y();
            long dz = SectionPos.z(key) - center.z();
            long d = dx * dx + dy * dy + dz * dz;
            if (d < bestDistance) {
                bestDistance = d;
                best = key;
            }
        }
        return best;
    }

    private void mesh(long key) {
        int x = SectionPos.x(key);
        int y = SectionPos.y(key);
        int z = SectionPos.z(key);
        if (y < level.getMinSection() || y >= level.getMaxSection()) {
            known.add(key);
            return;
        }
        LevelChunk chunk = level.getChunkSource().getChunk(x, z, ChunkStatus.FULL, false);
        if (chunk == null) {
            return; // akan diantre lagi lewat chunkLoaded
        }
        mesher.mesh(level, chunk, y, quads);
        if (quads.total() == 0) {
            if (known.contains(key)) {
                NativeBridge.removeSection(x, y, z);
            }
            known.add(key);
            return;
        }
        quads.pack();
        String error = NativeBridge.setSection(x, y, z, quads.count(0), quads.count(1), quads.count(2), quads.quads(),
                quads.lights());
        if (error != null) {
            Raybridge.LOGGER.warn("Section {} {} {} dilewati: {}", x, y, z, error);
        }
        known.add(key);
    }

    private void drop(long key) {
        queued.remove(key);
        if (known.remove(key) && NativeRuntime.running()) {
            NativeBridge.removeSection(SectionPos.x(key), SectionPos.y(key), SectionPos.z(key));
        }
    }

    public int queuedSections() {
        return queued.size();
    }
}
