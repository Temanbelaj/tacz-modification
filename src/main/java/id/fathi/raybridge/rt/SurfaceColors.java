package id.fathi.raybridge.rt;

import net.minecraft.client.Minecraft;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.client.renderer.block.model.BakedQuad;
import net.minecraft.client.renderer.texture.MissingTextureAtlasSprite;
import net.minecraft.client.renderer.texture.TextureAtlasSprite;
import net.minecraft.client.resources.model.BakedModel;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.util.RandomSource;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraftforge.client.model.data.ModelData;

import java.util.Arrays;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;

/**
 * Warna rata-rata tiap sisi balok untuk ray tracing: tekstur dari model yang sedang dipakai (jadi mengikuti
 * resource pack) dikali warna bioma. Rata-rata dihitung di ruang linear. Hanya untuk Render thread.
 */
final class SurfaceColors {
    private static final int MAX_SAMPLES = 32; // per sumbu, supaya resource pack resolusi tinggi tetap murah
    private static final int GRAY = 0x808080;
    private static final Direction[] DIRECTIONS = Direction.values();
    private static final float[] LINEAR = new float[256];

    static {
        for (int i = 0; i < 256; i++) {
            LINEAR[i] = (float) Math.pow(i / 255.0, 2.2); // sama dengan toLinear di common.glsl
        }
    }

    private final Map<BlockState, Face[]> cache = new IdentityHashMap<>();
    private final Map<TextureAtlasSprite, float[]> sprites = new IdentityHashMap<>();
    private final RandomSource random = RandomSource.create(42L);

    /** Model atau tekstur berubah. */
    void clear() {
        cache.clear();
        sprites.clear();
    }

    int color(ClientLevel level, BlockState state, BlockPos pos, int side) {
        Face[] faces = cache.get(state);
        if (faces == null) {
            faces = load(state);
            cache.put(state, faces);
        }
        Face face = faces[side];
        if (face == null) {
            int map = state.getMapColor(level, pos).col;
            return map == 0 ? GRAY : map;
        }
        if (face.tintIndex < 0) {
            return face.plain;
        }
        int tint;
        try {
            tint = Minecraft.getInstance().getBlockColors().getColor(state, level, pos, face.tintIndex) & 0xFFFFFF;
        } catch (RuntimeException e) {
            tint = 0xFFFFFF; // pewarna mod lain yang butuh data tambahan
        }
        return face.tinted(tint);
    }

    private Face[] load(BlockState state) {
        Face[] faces = new Face[DIRECTIONS.length];
        try {
            BakedModel model = Minecraft.getInstance().getBlockRenderer().getBlockModel(state);
            List<BakedQuad> loose = quads(model, state, null);
            Face any = null;
            for (int i = 0; i < faces.length; i++) {
                Face face = new Face();
                for (BakedQuad quad : quads(model, state, DIRECTIONS[i])) {
                    add(face, quad);
                }
                for (BakedQuad quad : loose) {
                    if (quad.getDirection() == DIRECTIONS[i]) {
                        add(face, quad);
                    }
                }
                if (face.finish()) {
                    faces[i] = face;
                    any = any == null ? face : any;
                }
            }
            if (any == null) {
                // Lava, peti, dan sejenisnya tidak punya quad di model baloknya.
                Face particle = new Face();
                particle.add(average(model.getParticleIcon(ModelData.EMPTY)), 1.0F, -1);
                any = particle.finish() ? particle : null;
            }
            for (int i = 0; i < faces.length; i++) {
                faces[i] = faces[i] == null ? any : faces[i];
            }
        } catch (RuntimeException e) {
            Arrays.fill(faces, null); // model mod lain yang tidak bisa dibaca di luar dunia: pakai warna peta
        }
        return faces;
    }

    private List<BakedQuad> quads(BakedModel model, BlockState state, Direction side) {
        random.setSeed(42L);
        return model.getQuads(state, side, random, ModelData.EMPTY, null);
    }

    private void add(Face face, BakedQuad quad) {
        face.add(average(quad.getSprite()), area(quad.getVertices()), quad.getTintIndex());
    }

    /** Luas quad dalam blok persegi. Posisi selalu tiga float pertama tiap vertex. */
    static float area(int[] vertices) {
        int stride = vertices.length / 4;
        float[] p = new float[12];
        for (int v = 0; v < 4; v++) {
            for (int a = 0; a < 3; a++) {
                p[v * 3 + a] = Float.intBitsToFloat(vertices[v * stride + a]);
            }
        }
        float ax = p[6] - p[0];
        float ay = p[7] - p[1];
        float az = p[8] - p[2];
        float bx = p[9] - p[3];
        float by = p[10] - p[4];
        float bz = p[11] - p[5];
        float x = ay * bz - az * by;
        float y = az * bx - ax * bz;
        float z = ax * by - ay * bx;
        return (float) Math.sqrt(x * x + y * y + z * z) * 0.5F;
    }

    /** Warna linear dikali alpha, lalu alpha rata-rata. Null kalau tekstur tidak ada. */
    private float[] average(TextureAtlasSprite sprite) {
        if (sprite == null || sprite.contents().name().equals(MissingTextureAtlasSprite.getLocation())) {
            return null;
        }
        float[] known = sprites.get(sprite);
        if (known != null) {
            return known;
        }
        int width = sprite.contents().width();
        int height = sprite.contents().height();
        int stepX = Math.max(1, width / MAX_SAMPLES);
        int stepY = Math.max(1, height / MAX_SAMPLES);
        double r = 0.0;
        double g = 0.0;
        double b = 0.0;
        double a = 0.0;
        int n = 0;
        for (int y = stepY / 2; y < height; y += stepY) {
            for (int x = stepX / 2; x < width; x += stepX) {
                int abgr = sprite.getPixelRGBA(0, x, y); // urutan byte NativeImage: merah di bit terendah
                float alpha = (abgr >>> 24) / 255.0F;
                r += LINEAR[abgr & 255] * alpha;
                g += LINEAR[abgr >> 8 & 255] * alpha;
                b += LINEAR[abgr >> 16 & 255] * alpha;
                a += alpha;
                n++;
            }
        }
        float[] result = {(float) (r / n), (float) (g / n), (float) (b / n), (float) (a / n)};
        sprites.put(sprite, result);
        return result;
    }

    /** Satu sisi: bagian polos dan bagian yang diwarnai bioma disimpan terpisah (sisi rumput punya keduanya). */
    static final class Face {
        private final float[] base = new float[3];
        private final float[] colored = new float[3];
        private float coverage;
        private int tintIndex = -1;
        private int plain;
        private int lastTint = -1;
        private int lastColor;

        /** Menumpuk quad berikutnya di atas yang sudah ada. */
        void add(float[] sprite, float area, int tint) {
            if (sprite == null || sprite[3] <= 0.0F) {
                return;
            }
            float share = Math.min(1.0F, area);
            float keep = 1.0F - sprite[3] * share;
            for (int i = 0; i < 3; i++) {
                base[i] *= keep;
                colored[i] *= keep;
                (tint >= 0 ? colored : base)[i] += sprite[i] * share;
            }
            coverage = coverage * keep + sprite[3] * share;
            if (tint >= 0) {
                tintIndex = tint;
            }
        }

        boolean finish() {
            if (coverage <= 0.0F) {
                return false;
            }
            plain = pack(0xFFFFFF);
            return true;
        }

        int tinted(int tint) {
            if (tint != lastTint) {
                lastTint = tint;
                // Dibulatkan supaya gradasi di perbatasan bioma tidak memecah penggabungan sisi.
                int rgb = pack(tint);
                lastColor = round(rgb >> 16 & 255) << 16 | round(rgb >> 8 & 255) << 8 | round(rgb & 255);
            }
            return lastColor;
        }

        private static int round(int c) {
            return Math.min(255, c + 2 & ~3);
        }

        private int pack(int tint) {
            int rgb = 0;
            for (int i = 0; i < 3; i++) {
                float c = (base[i] + colored[i] * LINEAR[tint >> 16 - 8 * i & 255]) / coverage;
                rgb = rgb << 8 | Math.min(255, Math.round((float) Math.pow(c, 1.0 / 2.2) * 255.0F));
            }
            return rgb;
        }
    }
}
