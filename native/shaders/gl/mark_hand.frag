#version 150 core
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
