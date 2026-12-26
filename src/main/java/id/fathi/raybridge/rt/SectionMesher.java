package id.fathi.raybridge.rt;

import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.tags.FluidTags;
import net.minecraft.world.level.LightLayer;
import net.minecraft.world.level.block.LeavesBlock;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.chunk.LevelChunk;
import net.minecraft.world.level.chunk.LevelChunkSection;
import net.minecraft.world.level.material.FluidState;
import net.minecraft.world.phys.AABB;
import net.minecraft.world.phys.shapes.VoxelShape;

/**
 * Membaca satu section 16x16x16 menjadi quad untuk struktur akselerasi. Kubus penuh, daun, dan air
 * digabung per bidang; slab, tangga, dan bentuk lain memakai kotak dari VoxelShape.
 * Tanaman, kaca, dan entity sengaja tidak dimasukkan.
 */
final class SectionMesher {
    private static final int SOLID = 0;
    private static final int FOLIAGE = 1;
    private static final int WATER = 2;
    private static final int WATER_SURFACE = 14; // dari 16; sumber air setinggi 8/9 blok
    private static final Direction[] DIRECTIONS = Direction.values();

    private static final byte KIND_NONE = 0;
    private static final byte KIND_FULL = 1;
    private static final byte KIND_LEAVES = 2;
    private static final byte KIND_WATER = 3;

    private final BlockState[] states = new BlockState[4096];
    private final byte[] kinds = new byte[4096];
    private final SurfaceColors colors = new SurfaceColors();
    private final FaceMerger merger = new FaceMerger();
    private final int[] shapeColors = new int[6];
    private final BlockPos.MutableBlockPos pos = new BlockPos.MutableBlockPos();
    private final BlockPos.MutableBlockPos neighbor = new BlockPos.MutableBlockPos();

    /** Model atau tekstur berubah. */
    void clearColors() {
        colors.clear();
    }

    void mesh(ClientLevel level, LevelChunk chunk, int sectionY, QuadBuffer out) {
        out.clear();
        LevelChunkSection section = chunk.getSection(chunk.getSectionIndexFromSectionY(sectionY));
        if (section.hasOnlyAir()) {
            return;
        }
        int baseX = chunk.getPos().getMinBlockX();
        int baseY = sectionY << 4;
        int baseZ = chunk.getPos().getMinBlockZ();
        boolean anyFull = false;
        boolean anyLeaves = false;
        boolean anyWater = false;

        for (int y = 0; y < 16; y++) {
            for (int z = 0; z < 16; z++) {
                for (int x = 0; x < 16; x++) {
                    int i = y << 8 | z << 4 | x;
                    BlockState state = section.getBlockState(x, y, z);
                    states[i] = state;
                    byte kind = KIND_NONE;
                    if (!state.isAir()) {
                        pos.set(baseX + x, baseY + y, baseZ + z);
                        kind = classify(level, state);
                        if (kind == KIND_NONE || kind == KIND_WATER) {
                            addShape(level, state, x, y, z, out);
                        }
                    }
                    kinds[i] = kind;
                    anyFull |= kind == KIND_FULL;
                    anyLeaves |= kind == KIND_LEAVES;
                    anyWater |= kind == KIND_WATER;
                }
            }
        }
        if (anyFull) {
            mergeFaces(level, KIND_FULL, SOLID, baseX, baseY, baseZ, out);
        }
        if (anyLeaves) {
            mergeFaces(level, KIND_LEAVES, FOLIAGE, baseX, baseY, baseZ, out);
        }
        if (anyWater) {
            mergeWater(level, baseX, baseY, baseZ, out);
        }
    }

    /** Memakai {@link #pos}. */
    private byte classify(ClientLevel level, BlockState state) {
        if (state.getBlock() instanceof LeavesBlock) {
            return KIND_LEAVES;
        }
        if (state.isSolidRender(level, pos)) {
            return KIND_FULL;
        }
        return state.getFluidState().is(FluidTags.WATER) ? KIND_WATER : KIND_NONE;
    }

    private void mergeFaces(ClientLevel level, byte kind, int layer, int baseX, int baseY, int baseZ, QuadBuffer out) {
        for (int face = 0; face < 6; face++) {
            Direction dir = DIRECTIONS[face];
            for (int plane = 0; plane < 16; plane++) {
                merger.clear();
                boolean any = false;
                for (int v = 0; v < 16; v++) {
                    for (int u = 0; u < 16; u++) {
                        int x = face >= 4 ? plane : u;
                        int y = face < 2 ? plane : v;
                        int z = face < 2 ? v : face < 4 ? plane : u;
                        int i = y << 8 | z << 4 | x;
                        if (kinds[i] != kind) {
                            continue;
                        }
                        int nx = x + dir.getStepX();
                        int ny = y + dir.getStepY();
                        int nz = z + dir.getStepZ();
                        neighbor.set(baseX + nx, baseY + ny, baseZ + nz);
                        if (hides(level, kind, nx, ny, nz)) {
                            continue;
                        }
                        pos.set(baseX + x, baseY + y, baseZ + z);
                        merger.set(u, v, key(level, states[i], neighbor, face));
                        any = true;
                    }
                }
                if (any) {
                    merger.flush(out, layer, face, (plane + (face & 1)) * 16);
                }
            }
        }
    }

    private boolean hides(ClientLevel level, byte kind, int nx, int ny, int nz) {
        byte other;
        if ((nx | ny | nz) >= 0 && nx < 16 && ny < 16 && nz < 16) {
            other = kinds[ny << 8 | nz << 4 | nx];
        } else {
            BlockState state = level.getBlockState(neighbor);
            other = state.isSolidRender(level, neighbor) ? KIND_FULL
                    : state.getBlock() instanceof LeavesBlock ? KIND_LEAVES : KIND_NONE;
        }
        return other == KIND_FULL || kind == KIND_LEAVES && other == KIND_LEAVES;
    }

    private void mergeWater(ClientLevel level, int baseX, int baseY, int baseZ, QuadBuffer out) {
        for (int y = 0; y < 16; y++) {
            merger.clear();
            boolean any = false;
            for (int z = 0; z < 16; z++) {
                for (int x = 0; x < 16; x++) {
                    if (kinds[y << 8 | z << 4 | x] != KIND_WATER) {
                        continue;
                    }
                    neighbor.set(baseX + x, baseY + y + 1, baseZ + z);
                    BlockState above = level.getBlockState(neighbor);
                    if (above.getFluidState().is(FluidTags.WATER) || above.isSolidRender(level, neighbor)) {
                        continue;
                    }
                    merger.set(x, z, FaceMerger.key(0x3F76E4, 0, level.getBrightness(LightLayer.SKY, neighbor),
                            level.getBrightness(LightLayer.BLOCK, neighbor)));
                    any = true;
                }
            }
            if (any) {
                merger.flush(out, WATER, Direction.UP.ordinal(), y * 16 + WATER_SURFACE);
            }
        }
    }

    /** Memakai {@link #pos}. */
    private void addShape(ClientLevel level, BlockState state, int x, int y, int z, QuadBuffer out) {
        int emission = state.getLightEmission(level, pos);
        FluidState fluid = state.getFluidState();
        for (int face = 0; face < 6; face++) {
            shapeColors[face] = colors.color(level, state, pos, face);
        }
        int sky = level.getBrightness(LightLayer.SKY, pos);
        int block = level.getBrightness(LightLayer.BLOCK, pos);
        if (fluid.is(FluidTags.LAVA)) {
            box(out, x * 16, y * 16, z * 16, x * 16 + 16, y * 16 + WATER_SURFACE, z * 16 + 16, shapeColors, 15, sky, block);
            return;
        }
        VoxelShape shape;
        if (state.canOcclude()) {
            shape = state.getOcclusionShape(level, pos);
        } else if (emission > 0) {
            shape = state.getShape(level, pos); // obor, lentera, dan sejenisnya sebagai sumber cahaya
        } else {
            return;
        }
        for (AABB b : shape.toAabbs()) {
            box(out, x * 16 + unit(b.minX), y * 16 + unit(b.minY), z * 16 + unit(b.minZ), x * 16 + unit(b.maxX),
                    y * 16 + unit(b.maxY), z * 16 + unit(b.maxZ), shapeColors, emission, sky, block);
        }
    }

    private static void box(QuadBuffer out, int x0, int y0, int z0, int x1, int y1, int z1, int[] rgb, int emission,
                            int sky, int block) {
        int dx = x1 - x0;
        int dy = y1 - y0;
        int dz = z1 - z0;
        out.add(SOLID, x0, y0, z0, dx, dz, 0, rgb[0], emission, sky, block);
        out.add(SOLID, x0, y1, z0, dx, dz, 1, rgb[1], emission, sky, block);
        out.add(SOLID, x0, y0, z0, dx, dy, 2, rgb[2], emission, sky, block);
        out.add(SOLID, x0, y0, z1, dx, dy, 3, rgb[3], emission, sky, block);
        out.add(SOLID, x0, y0, z0, dz, dy, 4, rgb[4], emission, sky, block);
        out.add(SOLID, x1, y0, z0, dz, dy, 5, rgb[5], emission, sky, block);
    }

    /** Memakai {@link #pos} untuk warna blok dan posisi di depan sisi untuk cahayanya. */
    private long key(ClientLevel level, BlockState state, BlockPos lit, int face) {
        return FaceMerger.key(colors.color(level, state, pos, face), state.getLightEmission(level, pos),
                level.getBrightness(LightLayer.SKY, lit), level.getBrightness(LightLayer.BLOCK, lit));
    }

    /** Koordinat 0..1 menjadi 1/16 blok, dibatasi karena sebagian bentuk melewati batas bloknya. */
    private static int unit(double v) {
        return Math.max(0, Math.min(16, (int) Math.round(v * 16.0)));
    }
}
