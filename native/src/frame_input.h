#pragma once
// Data per frame yang dikirim Java. Tata letaknya sama dengan FrameBlock di shaders/common.glsl
// dan FrameInput.java. Semua anggota berukuran kelipatan 16 byte, jadi cocok dengan std140.
#include <cstddef>
#include <cstdint>

namespace rb {

constexpr int kMaxEntityBoxes = 64;

enum FrameFlags : int32_t {
    kFlagStaticDepth = 1,
    kFlagRayTracing = 2,
    kFlagReflections = 4,
    kFlagShaderHand = 8,
};

struct FrameUniforms {
    float invViewProj[16];
    float viewProj[16];
    float prevViewProj[16];
    float camDelta[4];
    float sunDir[4];
    float sunColor[4];
    float skyColor[4];
    float rt0[4];
    float rt1[4];
    float camOffset[4];
    float jitter[4];
    float sizes[4];   // diisi native
    int32_t ints[4];
    int32_t anchor[4];
    float boxes[kMaxEntityBoxes * 3][4];
};

static_assert(sizeof(FrameUniforms) == 192 + 11 * 16 + kMaxEntityBoxes * 48, "tata letak FrameUniforms berubah");
static_assert(offsetof(FrameUniforms, boxes) == 368, "offset boxes berubah");

}  // namespace rb
