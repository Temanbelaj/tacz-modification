#version 150 core
// Menyalin warna sambil membalik sumbu Y: baris 0 di tekstur bersama = atas layar.
uniform sampler2D uSource;
uniform int uHeight;
out vec4 fragColor;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    fragColor = vec4(texelFetch(uSource, ivec2(p.x, uHeight - 1 - p.y), 0).rgb, 1.0);
}
