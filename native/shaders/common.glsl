// Tata letak data bersama untuk semua pass compute.
// HARUS sama dengan struct FrameUniforms di src/frame_input.h dan FrameInput.java.
#ifndef RB_COMMON_GLSL
#define RB_COMMON_GLSL

const int MAX_ENTITY_BOXES = 64;

const int FLAG_STATIC_DEPTH = 1;   // depth sebelum entity tersedia
const int FLAG_RT           = 2;   // hasil ray tracing dipakai di composite
const int FLAG_REFLECTIONS  = 4;
const int FLAG_SHADER_HAND  = 8;   // shaderpack aktif: tangan ada di depth dunia

layout(set = 0, binding = 0, std140) uniform FrameBlock {
    mat4 invViewProj;    // clip (dengan jitter) -> dunia relatif kamera
    mat4 viewProj;       // dunia relatif kamera -> clip, tanpa jitter
    mat4 prevViewProj;   // sama, frame sebelumnya
    vec4 camDelta;       // xyz = kamera sekarang - kamera frame lalu
    vec4 sunDir;         // xyz = arah menuju matahari/bulan, w = intensitas 0..1
    vec4 sunColor;       // rgb linear, w = radius sudut (radian)
    vec4 skyColor;       // rgb linear, w = sky light di kamera 0..1
    vec4 rt0;            // aoRadius, aoStrength, giStrength, shadowStrength
    vec4 rt1;            // giDistance, reflectionStrength, waktu (detik), kecerahan langit Minecraft 0,2..1
    vec4 camOffset;      // xyz = kamera - jangkar TLAS, w = opsi Brightness 0..1
    vec4 jitter;         // xy = geseran geometri dalam piksel (y ke bawah), z = waktu frame ms
    vec4 sizes;          // lebar, tinggi render aktif, 1/lebar, 1/tinggi
    ivec4 ints;          // indeks frame, jumlah kotak entity, FLAG_*, reset history
    ivec4 anchor;        // xyz = koordinat section jangkar TLAS, w = mode debug
    vec4 boxes[MAX_ENTITY_BOXES * 3]; // min, max, perpindahan (relatif kamera)
} u;

bool hasFlag(int f) { return (u.ints.z & f) != 0; }

// Baris 0 = atas layar. Depth memakai konvensi OpenGL 0..1.
vec3 ndcFromPixel(vec2 pixel, float depth) {
    vec2 uv = pixel * u.sizes.zw;
    return vec3(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth * 2.0 - 1.0);
}

vec3 worldFromDepth(vec2 pixel, float depth) {
    vec4 p = u.invViewProj * vec4(ndcFromPixel(pixel, depth), 1.0);
    return p.xyz / p.w;
}

// View bobbing Minecraft ada di matriks proyeksi, jadi mata tidak persis di titik (0,0,0).
// Ray kamera karena itu dimulai dari bidang near, bukan dari posisi kamera.
vec3 rayNear(vec2 pixel) { return worldFromDepth(pixel, 0.0); }
vec3 rayDirection(vec2 pixel) { return normalize(worldFromDepth(pixel, 0.99) - rayNear(pixel)); }
vec3 positionAt(vec2 pixel, float dist) { return rayNear(pixel) + rayDirection(pixel) * dist; }

vec2 pixelFromClip(vec4 clip) {
    vec2 ndc = clip.xy / clip.w;
    return vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * u.sizes.xy;
}

vec3 toLinear(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }
vec3 toGamma(vec3 c) { return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); }

// Kurva kecerahan light level Minecraft (dimensi tanpa ambient light).
float lightCurve(float level01) { return level01 / (4.0 - 3.0 * level01); }

#endif
