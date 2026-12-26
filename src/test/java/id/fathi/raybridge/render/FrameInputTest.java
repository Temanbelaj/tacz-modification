package id.fathi.raybridge.render;

import org.joml.Matrix4f;
import org.joml.Vector4f;
import org.junit.jupiter.api.Test;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

class FrameInputTest {

    /** Membaca struct C++ langsung, supaya perubahan di satu sisi saja langsung ketahuan. */
    @Test
    void layoutMatchesNativeStruct() throws IOException {
        String header = Files.readString(Path.of("native/src/frame_input.h"));
        String body = header.substring(header.indexOf("struct FrameUniforms {"), header.indexOf("static_assert"));
        Matcher m = Pattern.compile("(?:float|int32_t) (\\w+)\\[([^\\]]+)\\](?:\\[(\\d+)\\])?;").matcher(body);
        Map<String, Integer> offsets = new LinkedHashMap<>();
        int at = 0;
        while (m.find()) {
            offsets.put(m.group(1), at);
            int count = m.group(2).startsWith("kMaxEntityBoxes") ? FrameInput.MAX_ENTITY_BOXES * 3 : Integer.parseInt(m.group(2));
            at += 4 * count * (m.group(3) == null ? 1 : Integer.parseInt(m.group(3)));
        }
        assertEquals(FrameInput.BYTES, at);
        assertEquals(FrameInput.INV_VIEW_PROJ, offsets.get("invViewProj"));
        assertEquals(FrameInput.VIEW_PROJ, offsets.get("viewProj"));
        assertEquals(FrameInput.PREV_VIEW_PROJ, offsets.get("prevViewProj"));
        assertEquals(FrameInput.CAM_DELTA, offsets.get("camDelta"));
        assertEquals(FrameInput.SUN_DIR, offsets.get("sunDir"));
        assertEquals(FrameInput.SUN_COLOR, offsets.get("sunColor"));
        assertEquals(FrameInput.SKY_COLOR, offsets.get("skyColor"));
        assertEquals(FrameInput.RT0, offsets.get("rt0"));
        assertEquals(FrameInput.RT1, offsets.get("rt1"));
        assertEquals(FrameInput.CAM_OFFSET, offsets.get("camOffset"));
        assertEquals(FrameInput.JITTER, offsets.get("jitter"));
        assertEquals(FrameInput.INTS, offsets.get("ints"));
        assertEquals(FrameInput.ANCHOR, offsets.get("anchor"));
        assertEquals(FrameInput.BOXES, offsets.get("boxes"));
    }

    @Test
    void jitterMovesGeometryByExactlyThatManyPixels() {
        Matrix4f projection = new Matrix4f().setPerspective(1.2F, 16F / 9F, 0.05F, 700F);
        Matrix4f jittered = FrameInput.jitterProjection(projection, 0.3F, -0.2F, 1280, 720);
        Vector4f a = new Vector4f(0.4F, -0.7F, -5F, 1F).mul(projection);
        Vector4f b = new Vector4f(0.4F, -0.7F, -5F, 1F).mul(jittered);
        assertEquals(0.3F, (b.x / b.w - a.x / a.w) * 640F, 1e-3F);
        assertEquals(-0.2F, -(b.y / b.w - a.y / a.w) * 360F, 1e-3F);
    }

    @Test
    void motionMatricesDoNotContainJitter() {
        Matrix4f projection = new Matrix4f().setPerspective(1.2F, 16F / 9F, 0.05F, 700F);
        Matrix4f view = new Matrix4f().rotateX(0.4F).rotateY(2.2F);
        FrameInput in = new FrameInput();
        Matrix4f clean = new Matrix4f();
        in.matrices(view, FrameInput.jitterProjection(projection, 0.45F, -0.4F, 1280, 720), null, 0.45F, -0.4F, 1280,
                720, clean);
        assertTrue(clean.equals(new Matrix4f(projection).mul(view), 1e-5F));
        ByteBuffer raw = in.buffer();
        Matrix4f stored = new Matrix4f().set(FrameInput.PREV_VIEW_PROJ, raw);
        assertTrue(stored.equals(clean, 0F), "frame pertama: matriks lama = matriks sekarang");
    }

    @Test
    void entityBoxesAreLimited() {
        FrameInput in = new FrameInput();
        for (int i = 0; i < FrameInput.MAX_ENTITY_BOXES; i++) {
            assertTrue(in.addBox(0, 0, 0, 1, 1, 1, 0, 0, 0));
        }
        assertFalse(in.addBox(0, 0, 0, 1, 1, 1, 0, 0, 0));
        assertEquals(FrameInput.MAX_ENTITY_BOXES, in.boxCount());
    }
}
