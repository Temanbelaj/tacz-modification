// Dibuat otomatis oleh tools/gen_shaders.py dari shaders/gl. Jangan diedit.
#pragma once

static const char* const kGlCopyColorFrag = R"GLSL(#version 150 core
// Menyalin warna sambil membalik sumbu Y: baris 0 di tekstur bersama = atas layar.
uniform sampler2D uSource;
uniform int uHeight;
out vec4 fragColor;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    fragColor = vec4(texelFetch(uSource, ivec2(p.x, uHeight - 1 - p.y), 0).rgb, 1.0);
}
)GLSL";

static const char* const kGlCopyDepthFrag = R"GLSL(#version 150 core
uniform sampler2D uSource;
uniform int uHeight;
out vec4 fragColor;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    fragColor = vec4(texelFetch(uSource, ivec2(p.x, uHeight - 1 - p.y), 0).r, 0.0, 0.0, 1.0);
}
)GLSL";

static const char* const kGlFullscreenVert = R"GLSL(#version 150 core
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

static const char* const kGlMarkHandFrag = R"GLSL(#version 150 core
// Piksel yang digambar pada tahap tangan ditandai dengan depth negatif.
uniform sampler2D uSource;
uniform int uHeight;
out vec4 fragColor;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    float d = texelFetch(uSource, ivec2(p.x, uHeight - 1 - p.y), 0).r;
    if (d >= 1.0) discard;
    fragColor = vec4(-max(d, 1e-6), 0.0, 0.0, 1.0);
}
)GLSL";
