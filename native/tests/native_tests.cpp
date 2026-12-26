// Tes backend native di Linux memakai driver software (llvmpipe + lavapipe) atau GPU asli.
// Acuan dihitung ulang di CPU dengan presisi ganda dan kode yang terpisah dari shader.
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#include <GL/glx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>

#include "renderer.h"

using namespace rb;

static int g_failed = 0, g_passed = 0;
static void check(bool ok, const char* name, const std::string& detail = "") {
    (ok ? g_passed : g_failed)++;
    printf("%s %s%s%s\n", ok ? "LULUS " : "GAGAL ", name, detail.empty() ? "" : " | ", detail.c_str());
    fflush(stdout);
}
template <typename... A>
static std::string fmt(const char* f, A... a) {
    char b[256];
    snprintf(b, sizeof b, f, a...);
    return b;
}

static_assert(GL_RGBA16F_ == GL_RGBA16F && GL_R32F_ == GL_R32F && GL_RGBA8_ == GL_RGBA8 &&
              GL_DRAW_FRAMEBUFFER_BINDING_ == GL_DRAW_FRAMEBUFFER_BINDING &&
              GL_READ_FRAMEBUFFER_BINDING_ == GL_READ_FRAMEBUFFER_BINDING && GL_SAMPLER_BINDING_ == GL_SAMPLER_BINDING &&
              GL_VERTEX_ARRAY_BINDING_ == GL_VERTEX_ARRAY_BINDING && GL_CURRENT_PROGRAM_ == GL_CURRENT_PROGRAM &&
              GL_DEPTH_WRITEMASK_ == GL_DEPTH_WRITEMASK && GL_COLOR_WRITEMASK_ == GL_COLOR_WRITEMASK &&
              GL_COLOR_LOGIC_OP_ == GL_COLOR_LOGIC_OP && GL_LAYOUT_GENERAL_EXT_ == GL_LAYOUT_GENERAL_EXT &&
              GL_DEVICE_UUID_EXT_ == GL_DEVICE_UUID_EXT && GL_DEVICE_LUID_EXT_ == GL_DEVICE_LUID_EXT &&
              GL_NUM_DEVICE_UUIDS_EXT_ == GL_NUM_DEVICE_UUIDS_EXT && GL_TEXTURE_BINDING_2D_ == GL_TEXTURE_BINDING_2D &&
              GL_HANDLE_TYPE_OPAQUE_WIN32_EXT_ == GL_HANDLE_TYPE_OPAQUE_WIN32_EXT && GL_VIEWPORT_ == GL_VIEWPORT &&
              GL_FRAMEBUFFER_COMPLETE_ == GL_FRAMEBUFFER_COMPLETE && GL_ACTIVE_TEXTURE_ == GL_ACTIVE_TEXTURE,
              "konstanta OpenGL tidak cocok dengan header resmi");

// ---------- matematika acuan (double, kolom-mayor) ----------
struct V3 { double x, y, z; };
static V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V3 operator*(V3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
static V3 operator*(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
static double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 norm(V3 a) { return a * (1.0 / std::sqrt(dot(a, a))); }
struct M4 { double m[16]{}; };
static M4 mul(const M4& a, const M4& b) {
    M4 r;
    for (int c = 0; c < 4; c++) for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) r.m[c * 4 + i] += a.m[k * 4 + i] * b.m[c * 4 + k];
    return r;
}
static std::array<double, 4> apply(const M4& a, V3 v, double w = 1) {
    std::array<double, 4> r{};
    const double in[4] = {v.x, v.y, v.z, w};
    for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) r[size_t(i)] += a.m[k * 4 + i] * in[k];
    return r;
}
static M4 identity() { M4 r; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
static M4 perspective(double fovDeg, double aspect, double n, double f) {
    M4 r; const double t = 1 / std::tan(fovDeg * M_PI / 360);
    r.m[0] = t / aspect; r.m[5] = t; r.m[10] = (f + n) / (n - f); r.m[11] = -1; r.m[14] = 2 * f * n / (n - f);
    return r;
}
static M4 rotX(double d) { M4 r = identity(); double a = d * M_PI / 180; r.m[5] = r.m[10] = cos(a); r.m[6] = sin(a); r.m[9] = -sin(a); return r; }
static M4 rotY(double d) { M4 r = identity(); double a = d * M_PI / 180; r.m[0] = r.m[10] = cos(a); r.m[2] = -sin(a); r.m[8] = sin(a); return r; }
static M4 translation(double x, double y, double z) { M4 r = identity(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r; }
static M4 inverse(const M4& a) {
    double w[4][8] = {};
    for (int r = 0; r < 4; r++) { for (int c = 0; c < 4; c++) w[r][c] = a.m[c * 4 + r]; w[r][4 + r] = 1; }
    for (int c = 0; c < 4; c++) {
        int p = c; for (int r = c + 1; r < 4; r++) if (fabs(w[r][c]) > fabs(w[p][c])) p = r;
        for (int k = 0; k < 8; k++) std::swap(w[c][k], w[p][k]);
        const double d = w[c][c]; for (int k = 0; k < 8; k++) w[c][k] /= d;
        for (int r = 0; r < 4; r++) if (r != c) { const double f = w[r][c]; for (int k = 0; k < 8; k++) w[r][k] -= f * w[c][k]; }
    }
    M4 out; for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) out.m[c * 4 + r] = w[r][4 + c];
    return out;
}

// ---------- dunia uji: kotak-kotak sejajar sumbu ----------
struct Box { V3 lo, hi; uint32_t rgb; int emission; int layer; bool entity; };
struct Hit { double t = 1e30; V3 n{0, 0, 0}; const Box* box = nullptr; };
static Hit cast(const std::vector<Box>& w, V3 o, V3 d, double tMax, int layerMask, bool entities = false) {
    Hit best; best.t = tMax;
    for (auto& b : w) {
        if (!(layerMask & (1 << b.layer)) || (b.entity && !entities)) continue;
        const double lo[3] = {b.lo.x, b.lo.y, b.lo.z}, hi[3] = {b.hi.x, b.hi.y, b.hi.z}, oo[3] = {o.x, o.y, o.z}, dd[3] = {d.x, d.y, d.z};
        // Setiap sisi diuji sebagai permukaan dua arah, sama seperti segitiga tanpa culling.
        for (int a = 0; a < 3; a++) for (int side = 0; side < 2; side++) {
            if (b.layer == 2 && !(a == 1 && side == 1)) continue;  // air hanya punya permukaan atas
            if (fabs(dd[a]) < 1e-12) continue;
            const double t = ((side ? hi[a] : lo[a]) - oo[a]) / dd[a];
            if (t <= 0 || t >= best.t) continue;
            bool in = true;
            for (int k = 0; k < 3; k++) if (k != a) { const double p = oo[k] + dd[k] * t; if (p < lo[k] || p > hi[k]) in = false; }
            if (!in) continue;
            best.t = t; best.box = &b; best.n = {0, 0, 0};
            (a == 0 ? best.n.x : a == 1 ? best.n.y : best.n.z) = side ? 1 : -1;
        }
    }
    return best;
}

constexpr int W = 320, H = 184;
struct Cam { V3 pos; double yaw, pitch, fov = 70; V3 bob{0, 0, 0}; };
struct View { M4 vp, vpJ, invJ; };
static View makeView(const Cam& c, double jx, double jy) {
    M4 p = mul(perspective(c.fov, double(W) / H, 0.05, 768), translation(c.bob.x, c.bob.y, c.bob.z));
    M4 v = mul(rotX(c.pitch), rotY(c.yaw + 180));
    View r;
    r.vp = mul(p, v);
    r.vpJ = mul(translation(2 * jx / W, -2 * jy / H, 0), r.vp);
    r.invJ = inverse(r.vpJ);
    return r;
}
static V3 unproject(const View& v, double px, double py, double depth) {
    auto p = apply(v.invJ, {px / W * 2 - 1, 1 - py / H * 2, depth * 2 - 1});
    return {p[0] / p[3], p[1] / p[3], p[2] / p[3]};
}
struct Raster { std::vector<float> depth; std::vector<Hit> hits; std::vector<V3> rel; };
static Raster raster(const std::vector<Box>& w, const Cam& c, const View& v, bool entities) {
    Raster r; r.depth.assign(W * H, 1.f); r.hits.resize(W * H); r.rel.resize(W * H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        const V3 a = unproject(v, x + .5, y + .5, 0), b = unproject(v, x + .5, y + .5, 1);
        const V3 d = norm(b - a);
        Hit h = cast(w, c.pos + a, d, 700, 7, entities);
        const size_t i = size_t(y * W + x);
        r.hits[i] = h;
        if (!h.box) continue;
        const V3 rel = a + d * h.t;
        r.rel[i] = rel;
        auto cl = apply(v.vpJ, rel);
        r.depth[i] = float(cl[2] / cl[3] * .5 + .5);
    }
    return r;
}

// ---------- OpenGL ----------
static Display* dpy;
static void makeContext() {
    dpy = XOpenDisplay(nullptr);
    if (!dpy) { printf("tidak ada X display\n"); exit(2); }
    const int attr[] = {GLX_RENDER_TYPE, GLX_RGBA_BIT, GLX_DRAWABLE_TYPE, GLX_PBUFFER_BIT, None};
    int n; GLXFBConfig* cfg = glXChooseFBConfig(dpy, DefaultScreen(dpy), attr, &n);
    auto create = (PFNGLXCREATECONTEXTATTRIBSARBPROC)glXGetProcAddressARB((const GLubyte*)"glXCreateContextAttribsARB");
    // Minecraft 1.20.1 meminta OpenGL 3.2 core forward-compatible.
    const int ca[] = {GLX_CONTEXT_MAJOR_VERSION_ARB, 3, GLX_CONTEXT_MINOR_VERSION_ARB, 2, GLX_CONTEXT_PROFILE_MASK_ARB,
                      GLX_CONTEXT_CORE_PROFILE_BIT_ARB, GLX_CONTEXT_FLAGS_ARB, GLX_CONTEXT_FORWARD_COMPATIBLE_BIT_ARB, None};
    GLXContext ctx = create(dpy, cfg[0], nullptr, True, ca);
    const int pa[] = {GLX_PBUFFER_WIDTH, 64, GLX_PBUFFER_HEIGHT, 64, None};
    glXMakeCurrent(dpy, glXCreatePbuffer(dpy, cfg[0], pa), ctx);
}
static ::GLuint texture(::GLenum internal, ::GLenum format, ::GLenum type, const void* data, int w = W, int h = H) {
    ::GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, ::GLint(internal), w, h, 0, format, type, data);
    return t;
}
static std::vector<float> flip(const std::vector<float>& v) {
    std::vector<float> o(v.size());
    for (int y = 0; y < H; y++) std::copy_n(&v[size_t(y * W)], W, &o[size_t((H - 1 - y) * W)]);
    return o;
}
static ::GLuint depthTexture(const std::vector<float>& d) { auto f = flip(d); return texture(GL_DEPTH32F_STENCIL8, GL_DEPTH_STENCIL, GL_FLOAT_32_UNSIGNED_INT_24_8_REV, [&] {
        static std::vector<uint8_t> packed; packed.assign(f.size() * 8, 0);
        for (size_t i = 0; i < f.size(); i++) std::memcpy(&packed[i * 8], &f[i], 4);
        return packed.data(); }()); }

static float half(uint16_t h) {
    const int s = h >> 15, e = (h >> 10) & 31, m = h & 1023;
    const float v = e == 0 ? std::ldexp(float(m), -24) : e == 31 ? INFINITY : std::ldexp(float(m + 1024), e - 25);
    return s ? -v : v;
}
static std::vector<float> readHalf(Renderer& r, const char* name, int channels) {
    auto b = r.readback(r.debugImage(name), uint32_t(channels * 2));
    std::vector<float> out(b.size() / 2);
    for (size_t i = 0; i < out.size(); i++) { uint16_t v; std::memcpy(&v, &b[i * 2], 2); out[i] = half(v); }
    return out;
}
static std::vector<float> readFloat(Renderer& r, const char* name) {
    auto b = r.readback(r.debugImage(name), 4);
    std::vector<float> out(b.size() / 4); std::memcpy(out.data(), b.data(), b.size());
    return out;
}

// ---------- pengisian data frame ----------
struct Sun { V3 dir; double intensity = 1, radius = 0.0005; V3 color{1, 0.95, 0.85}, sky{0.35, 0.5, 0.8}; };
static void put(float* dst, const M4& m) { for (int i = 0; i < 16; i++) dst[i] = float(m.m[i]); }
static FrameUniforms frame(const Cam& now, const Cam& before, const View& v, const View& pv, double jx, double jy,
                           const Sun& s, int index, int flags) {
    FrameUniforms f{};
    put(f.invViewProj, v.invJ); put(f.viewProj, v.vp); put(f.prevViewProj, pv.vp);
    const V3 d = now.pos - before.pos;
    f.camDelta[0] = float(d.x); f.camDelta[1] = float(d.y); f.camDelta[2] = float(d.z);
    const V3 l = norm(s.dir);
    float sd[4] = {float(l.x), float(l.y), float(l.z), float(s.intensity)}, sc[4] = {float(s.color.x), float(s.color.y), float(s.color.z), float(s.radius)},
          sk[4] = {float(s.sky.x), float(s.sky.y), float(s.sky.z), 1.f}, r0[4] = {2.5f, 1.f, 1.f, .55f}, r1[4] = {32.f, 1.f, 0.f, .6f};
    std::memcpy(f.sunDir, sd, 16); std::memcpy(f.sunColor, sc, 16); std::memcpy(f.skyColor, sk, 16); std::memcpy(f.rt0, r0, 16); std::memcpy(f.rt1, r1, 16);
    const V3 c = now.pos;
    const int ax = int(floor(c.x / 16)), ay = int(floor(c.y / 16)), az = int(floor(c.z / 16));
    f.camOffset[0] = float(c.x - ax * 16); f.camOffset[1] = float(c.y - ay * 16); f.camOffset[2] = float(c.z - az * 16);
    f.camOffset[3] = .5f; f.anchor[0] = ax; f.anchor[1] = ay; f.anchor[2] = az;
    f.jitter[0] = float(jx); f.jitter[1] = float(jy); f.jitter[2] = 16.6f;
    f.ints[0] = index; f.ints[2] = flags;
    return f;
}

// Memecah kotak dunia menjadi quad per section, seperti yang dikerjakan mesher Java.
static void upload(RtScene& scene, const std::vector<Box>& world, int sky = 15, int block = 0) {
    struct S { std::vector<PackedQuad> q[3]; };
    std::vector<std::pair<SectionPos, S>> all;
    auto at = [&](SectionPos p) -> S& { for (auto& e : all) if (e.first == p) return e.second; all.push_back({p, {}}); return all.back().second; };
    for (auto& b : world) {
        if (b.entity) continue;
        const int x0 = int(floor(b.lo.x / 16)), x1 = int(ceil(b.hi.x / 16)) - 1, y0 = int(floor(b.lo.y / 16)), y1 = int(ceil(b.hi.y / 16)) - 1, z0 = int(floor(b.lo.z / 16)), z1 = int(ceil(b.hi.z / 16)) - 1;
        for (int sx = x0; sx <= x1; sx++) for (int sy = y0; sy <= y1; sy++) for (int sz = z0; sz <= z1; sz++) {
            const double base[3] = {sx * 16., sy * 16., sz * 16.}, wl[3] = {b.lo.x, b.lo.y, b.lo.z}, wh[3] = {b.hi.x, b.hi.y, b.hi.z};
            int lo[3], hi[3];
            for (int a = 0; a < 3; a++) { lo[a] = int(lround((std::max(wl[a], base[a]) - base[a]) * 16)); hi[a] = int(lround((std::min(wh[a], base[a] + 16) - base[a]) * 16)); }
            for (int face = 0; face < 6; face++) {
                const int axis = face < 2 ? 1 : face < 4 ? 2 : 0; const bool pos = face & 1;
                if (b.layer == 2 && face != 1) continue;
                if (pos ? wh[axis] > base[axis] + 16 : wl[axis] < base[axis]) continue;  // sisi ini milik section lain
                PackedQuad q{}; int o[3] = {lo[0], lo[1], lo[2]}; if (pos) o[axis] = hi[axis];
                const int u = face >= 4 ? 2 : 0, v = face < 2 ? 2 : 1;
                for (int a = 0; a < 3; a++) q.origin[a] = uint16_t(o[a]);
                q.sizeU = uint16_t(hi[u] - lo[u]); q.sizeV = uint16_t(hi[v] - lo[v]); q.face = uint16_t(face); q.material = b.rgb | uint32_t(b.emission) << 24;
                at({sx, sy, sz}).q[b.layer].push_back(q);
            }
        }
    }
    for (auto& [p, s] : all) {
        std::vector<PackedQuad> q; uint32_t counts[3];
        for (int l = 0; l < 3; l++) { counts[l] = uint32_t(s.q[l].size()); q.insert(q.end(), s.q[l].begin(), s.q[l].end()); }
        std::vector<uint8_t> li(q.size(), uint8_t(sky | block << 4));
        scene.setSection(p, q.data(), li.data(), counts);
    }
}

static double curve(double l) { return l / (4 - 3 * l); }
static V3 linear(uint32_t c) { auto f = [](int v) { return pow(v / 255., 2.2); }; return {f(c >> 16 & 255), f(c >> 8 & 255), f(c & 255)}; }

// Menyimpan adegan contoh sebelum dan sesudah ray tracing sebagai PPM.
static void dump(Renderer& r, const std::vector<Box>& world, Sun sun, const std::string& dir) {
    Cam c{{8.3, 67.4, 1.2}, 3, 22}; const View v = makeView(c, 0, 0); const Raster ra = raster(world, c, v, false);
    sun.radius = .02; std::vector<uint8_t> img(W * H * 4, 255);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        const Hit& h = ra.hits[size_t(y * W + x)]; V3 col{120, 167, 255}; // langit
        if (h.box) { const double s = h.n.y > .5 ? 1 : h.n.y < -.5 ? .5 : fabs(h.n.z) > .5 ? .8 : .6; const V3 p = c.pos + ra.rel[size_t(y * W + x)]; const int chk = (int(floor(p.x * 4)) + int(floor(p.y * 4 + .01)) + int(floor(p.z * 4))) & 1; const uint32_t m = h.box->rgb; col = V3{double(m >> 16 & 255), double(m >> 8 & 255), double(m & 255)} * (s * (chk ? 1 : .93)); }
        uint8_t* d = &img[size_t(((H - 1 - y) * W + x) * 4)]; d[0] = uint8_t(col.x); d[1] = uint8_t(col.y); d[2] = uint8_t(col.z);
    }
    ::GLuint t = texture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, img.data()), tt = texture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr), fbo; glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tt, 0);
    auto save = [&](const std::string& name) { std::vector<uint8_t> px(W * H * 4); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); FILE* f = fopen((dir + "/" + name + ".ppm").c_str(), "wb"); fprintf(f, "P6 %d %d 255\n", W, H); for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) fwrite(&px[size_t((y * W + x) * 4)], 1, 3, f); fclose(f); };
    int mode = 0; for (const char* name : {"sebelum", "sesudah", "normal", "ao", "matahari", "gi", "refleksi"}) {
        const int dbg[] = {0, 0, 3, 4, 5, 6, 7}; const int fl = mode == 0 ? 0 : kFlagRayTracing | kFlagReflections;
        for (int i = 0; i < (mode == 1 ? 40 : 2); i++) { ::GLuint d = depthTexture(ra.depth); FrameUniforms f = frame(c, c, v, v, 0, 0, sun, 1000 + mode * 50 + i, fl); f.anchor[3] = dbg[mode]; r.captureWorldDepth(d, W, H); r.renderFrame(t, W, H, fbo, f, 64); glDeleteTextures(1, &d); }
        save(name); mode++;
    }
}

int main() {
    makeContext();
    const std::string dir = "/tmp/raybridge-test";
    [[maybe_unused]] int rc = system(("mkdir -p " + dir).c_str());
    openLog(dir + "/native.log");

    Renderer r;
    InitOptions o; o.validation = true; o.paths = {dir, dir};
    try { r.init(o); } catch (const std::exception& e) { check(false, "init", e.what()); return 1; }
    check(r.context().info.matchesGl, "GPU Vulkan cocok dengan GPU OpenGL (UUID)", r.context().info.name);
    check(r.context().info.externalMemory, "memori bersama Vulkan-OpenGL aktif");
    check(r.context().info.rayQuery, "VK_KHR_ray_query tersedia");
    printf("       sinkronisasi: %s\n", r.cpuSync() ? "CPU (driver software tidak punya GL_EXT_semaphore)" : "semaphore");

    // --- DLSS SDK asli pada mesin tanpa GPU NVIDIA ---
    check(Dlss::compiledIn(), "DLSS SDK resmi ikut dikompilasi");
    check(!r.dlss().available() && !r.dlss().reason().empty(), "DLSS menolak dengan alasan jelas di GPU non-RTX", r.dlss().reason());
    {
        auto ie = Dlss::instanceExtensions(o.paths);
        auto de = Dlss::deviceExtensions(o.paths, r.context().instance, r.context().physical);
        printf("       NGX meminta %zu ekstensi instance dan %zu ekstensi device:", ie.size(), de.size());
        for (auto& e : ie) printf(" %s", e.c_str());
        for (auto& e : de) printf(" %s", e.c_str());
        printf("\n");
        check(true, "pemanggilan NGX SDK tidak membuat proses crash");
        TargetConfig bad; bad.maxRenderWidth = W; bad.maxRenderHeight = H; bad.outputWidth = W * 2; bad.outputHeight = H * 2; bad.dlss = true;
        bool threw = false; try { r.configure(bad); } catch (const Error&) { threw = true; }
        check(threw, "konfigurasi DLSS ditolak bila DLSS tidak tersedia");
        bad.dlss = false; threw = false; try { r.configure(bad); } catch (const Error&) { threw = true; }
        check(threw, "tidak ada upscaling pengganti diam-diam");
    }

    TargetConfig cfg; cfg.maxRenderWidth = cfg.outputWidth = W; cfg.maxRenderHeight = cfg.outputHeight = H;
    r.configure(cfg);

    // Target "framebuffer Minecraft".
    ::GLuint mainTex = texture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr), mainFbo;
    glGenFramebuffers(1, &mainFbo); glBindFramebuffer(GL_FRAMEBUFFER, mainFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mainTex, 0);
    std::mt19937 rng(7);
    std::vector<uint8_t> pattern(W * H * 4);
    for (size_t i = 0; i < pattern.size(); i++) pattern[i] = i % 4 == 3 ? 255 : uint8_t(rng());
    ::GLuint colorTex = texture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, pattern.data());

    const Sun sun{{0.45, 0.8, -0.35}};
    std::vector<Box> world = {
        {{-32, 64, -32}, {48, 65, 48}, 0x7FB238, 0, 0, false},   // lantai
        {{8, 65, 8}, {9, 66, 9}, 0x909090, 0, 0, false},         // kubus
        {{4, 65, 6}, {5, 68, 12}, 0xFF0000, 0, 0, false},        // dinding merah
        {{10, 65, 4}, {14, 65.875, 9}, 0x3F76E4, 0, 2, false},   // permukaan air
        {{10, 65, 9}, {14, 67, 10}, 0xF0F0F0, 0, 0, false},      // dinding putih di belakang air
        {{6, 65, 13}, {7, 66, 14}, 0xFFD080, 15, 0, false},      // blok bercahaya
    };
    const Cam cam{{8.3, 67.4, 1.2}, 3, 22};

    auto near = [](double a, double b, double t) { return fabs(a - b) <= t; };
    auto submit = [&](const Raster& stat, const Raster& full, const FrameUniforms& f, uint32_t builds = 64) {
        ::GLuint a = depthTexture(stat.depth), b = depthTexture(full.depth);
        r.captureStaticDepth(a, W, H); r.captureWorldDepth(b, W, H);
        r.renderFrame(colorTex, W, H, mainFbo, f, builds);
        glDeleteTextures(1, &a); glDeleteTextures(1, &b);
    };

    // --- 1. lintasan lengkap GL -> Vulkan -> GL tanpa efek ---
    {
        const View v = makeView(cam, 0, 0); const Raster ra = raster(world, cam, v, false);
        submit(ra, ra, frame(cam, cam, v, v, 0, 0, sun, 1, kFlagStaticDepth));
        std::vector<uint8_t> out(pattern.size()); glBindFramebuffer(GL_FRAMEBUFFER, mainFbo);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
        int worst = 0; for (size_t i = 0; i < out.size(); i++) if (i % 4 != 3) worst = std::max(worst, abs(int(out[i]) - int(pattern[i])));
        check(worst <= 1, "gambar utuh dan tidak terbalik lewat memori bersama", fmt("selisih maks %d/255", worst));
    }
    // --- 2. state OpenGL dikembalikan ---
    {
        glEnable(GL_BLEND); glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glColorMask(1, 0, 1, 0); glViewport(3, 5, 77, 88); glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, colorTex);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, mainTex); glActiveTexture(GL_TEXTURE2); glBindFramebuffer(GL_FRAMEBUFFER, mainFbo);
        const View v = makeView(cam, 0, 0); const Raster ra = raster(world, cam, v, false);
        ::GLuint d = depthTexture(ra.depth); glBindTexture(GL_TEXTURE_2D, colorTex);
        r.captureWorldDepth(d, W, H); r.renderFrame(colorTex, W, H, mainFbo, frame(cam, cam, v, v, 0, 0, sun, 2, 0), 0);
        ::GLint vp[4], t2, t0, at, fb; ::GLboolean cm[4], dm; glGetIntegerv(GL_VIEWPORT, vp); glGetIntegerv(GL_ACTIVE_TEXTURE, &at); glGetIntegerv(GL_TEXTURE_BINDING_2D, &t2); glGetBooleanv(GL_COLOR_WRITEMASK, cm); glGetBooleanv(GL_DEPTH_WRITEMASK, &dm); glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fb);
        glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_TEXTURE_BINDING_2D, &t0);
        const bool ok = vp[0] == 3 && vp[3] == 88 && at == GL_TEXTURE2 && t2 == ::GLint(colorTex) && t0 == ::GLint(mainTex) && cm[0] && !cm[1] && cm[2] && !cm[3] && dm && fb == ::GLint(mainFbo) && glIsEnabled(GL_BLEND) && glIsEnabled(GL_DEPTH_TEST);
        check(ok, "state OpenGL Minecraft dikembalikan persis"); check(glGetError() == GL_NO_ERROR, "tidak ada error OpenGL");
        glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glColorMask(1, 1, 1, 1); glDeleteTextures(1, &d);
    }
    // --- 3. motion vector ---
    auto motionError = [&](const Cam& now, const Cam& before, double jx, double jy, const char* name, double tol) {
        const View v = makeView(now, jx, jy), pv = makeView(before, 0, 0); const Raster ra = raster(world, now, v, false);
        submit(ra, ra, frame(now, before, v, pv, jx, jy, sun, 3, kFlagStaticDepth));
        auto mv = readHalf(r, "motion", 2); double worst = 0, largest = 0; int n = 0;
        for (int i = 0; i < W * H; i++) {
            const Hit& h = ra.hits[size_t(i)]; V3 rel;
            if (h.box) rel = ra.rel[size_t(i)]; else rel = unproject(v, i % W + .5, i / W + .5, 1);
            const auto c = apply(v.vp, rel), p = apply(pv.vp, h.box ? rel + (now.pos - before.pos) : rel);
            if (p[3] <= 0.1) continue;
            const double ex = (p[0] / p[3] - c[0] / c[3]) * .5 * W, ey = -(p[1] / p[3] - c[1] / c[3]) * .5 * H;
            if (fabs(ex) > 400 || fabs(ey) > 400) continue;
            const double len = std::hypot(ex, ey);
            worst = std::max(worst, std::hypot(ex - mv[size_t(i) * 2], ey - mv[size_t(i) * 2 + 1]) / std::max(1.0, len * .1)); largest = std::max(largest, len); n++;
        }
        check(worst < tol && n > W * H / 2, name, fmt("galat maks %.4f px, gerak terbesar %.1f px, %d piksel", worst, largest, n));
    };
    motionError(cam, cam, 0.37, -0.21, "motion vector nol saat kamera diam walau ada jitter", 0.01);
    { Cam b = cam; b.pos = cam.pos + V3{-0.21, 0.05, -0.33}; motionError(cam, b, 0.25, 0.4, "motion vector translasi kamera", 0.05); }
    { Cam b = cam; b.yaw -= 4; b.pitch += 1.5; motionError(cam, b, -0.4, 0.1, "motion vector rotasi kamera", 0.05); }
    { Cam a = cam, b = cam; a.bob = {0.03, -0.05, 0}; b.bob = {-0.02, -0.01, 0}; b.pos = cam.pos + V3{0.1, 0, -0.2}; b.fov = 66; motionError(a, b, 0.1, 0.3, "motion vector dengan view bobbing dan perubahan FOV", 0.05); }

    // --- 4. entity bergerak dan tangan ---
    {
        std::vector<Box> withEntity = world; withEntity.push_back({{6.4, 65, 5}, {7.0, 66.8, 5.6}, 0x00AA00, 0, 0, true});
        const View v = makeView(cam, .2, .1); const Raster st = raster(world, cam, v, false), fu = raster(withEntity, cam, v, true);
        FrameUniforms f = frame(cam, cam, v, v, .2, .1, sun, 4, kFlagStaticDepth); f.ints[1] = 1; const V3 delta{0.15, 0, 0.05};
        const float bx[3][4] = {{float(6.3 - cam.pos.x), float(64.9 - cam.pos.y), float(4.9 - cam.pos.z), 0}, {float(7.1 - cam.pos.x), float(66.9 - cam.pos.y), float(5.7 - cam.pos.z), 0}, {float(delta.x), 0, float(delta.z), 0}};
        std::memcpy(f.boxes, bx, sizeof bx);
        std::vector<float> hand(W * H, 1.f); for (int y = H - 50; y < H; y++) for (int x = W - 90; x < W; x++) hand[size_t(y * W + x)] = 0.93f;
        ::GLuint a = depthTexture(st.depth), b = depthTexture(fu.depth), hd = depthTexture(hand);
        r.captureStaticDepth(a, W, H); r.captureWorldDepth(b, W, H); r.captureHandDepth(hd, W, H); r.renderFrame(colorTex, W, H, mainFbo, f, 0);
        glDeleteTextures(1, &a); glDeleteTextures(1, &b); glDeleteTextures(1, &hd);
        auto mv = readHalf(r, "motion", 2); auto dep = readFloat(r, "depth"); double worst = 0, still = 0; int n = 0, ground = 0; bool handOk = true;
        for (int i = 0; i < W * H; i++) {
            const int x = i % W, y = i / W; const double mx = mv[size_t(i) * 2], my = mv[size_t(i) * 2 + 1];
            if (y >= H - 50 && x >= W - 90) { handOk &= mx == 0 && my == 0 && near(dep[size_t(i)], 0.93, 1e-6); continue; }
            const Hit& h = fu.hits[size_t(i)];
            if (h.box && h.box->entity) { const auto c = apply(v.vp, fu.rel[size_t(i)]), p = apply(v.vp, fu.rel[size_t(i)] - delta); worst = std::max(worst, std::hypot((p[0] / p[3] - c[0] / c[3]) * .5 * W - mx, -(p[1] / p[3] - c[1] / c[3]) * .5 * H - my)); n++; }
            else { still = std::max(still, std::hypot(mx, my)); ground++; }
        }
        check(n > 200 && worst < 0.05, "entity bergerak punya motion vector sendiri", fmt("galat maks %.4f px pada %d piksel", worst, n));
        check(ground > 1000 && still < 0.01, "tanah di sekitar entity tetap diam", fmt("gerak maks %.4f px", still));
        check(handOk, "piksel tangan/senjata: motion nol dan depth utuh");
    }

    // --- 4b. tangan versi shaderpack: ada di depth dunia, dimampatkan di bawah 0,5625 ---
    {
        Cam b = cam; b.yaw -= 4; const View v = makeView(cam, 0, 0), pv = makeView(b, 0, 0); Raster ra = raster(world, cam, v, false);
        for (int y = H - 50; y < H; y++) for (int x = W - 90; x < W; x++) ra.depth[size_t(y * W + x)] = 0.55f;
        submit(ra, ra, frame(cam, b, v, pv, 0, 0, sun, 5, kFlagStaticDepth | kFlagShaderHand));
        auto mv = readHalf(r, "motion", 2); auto dep = readFloat(r, "depth"); double hand = 0, rest = 1e9; bool depthOk = true;
        for (int i = 0; i < W * H; i++) { const double l = std::hypot(mv[size_t(i) * 2], mv[size_t(i) * 2 + 1]); if (i / W >= H - 50 && i % W >= W - 90) { hand = std::max(hand, l); depthOk &= near(dep[size_t(i)], 0.55, 1e-6); } else rest = std::min(rest, l); }
        check(hand == 0 && depthOk && rest > 1, "tangan shaderpack diam saat menoleh, dunia tetap bergerak", fmt("tangan %.3f px, dunia minimal %.1f px", hand, rest));
    }

    // --- 5. ray tracing dibandingkan dengan pelacak CPU ---
    cfg.rayTracing = true; r.configure(cfg); upload(r.scene(), world);
    const View v = makeView(cam, 0, 0); const Raster ra = raster(world, cam, v, false);
    const int rtFlags = kFlagStaticDepth | kFlagRayTracing | kFlagReflections; const V3 L = norm(sun.dir);
    for (int i = 0; i < 48; i++) submit(ra, ra, frame(cam, cam, v, v, 0, 0, sun, 100 + i, rtFlags));
    check(r.scene().sectionCount() > 0 && r.scene().pendingCount() == 0, "struktur akselerasi terbangun", fmt("%zu section, %llu segitiga, %.0f KB", r.scene().sectionCount(), (unsigned long long)r.scene().triangleCount(), r.scene().accelBytes() / 1024.));
    {
        auto g = readHalf(r, "gbuffer", 4); auto meta = r.readback(r.debugImage("meta"), 4); int bad = 0, n = 0, known = 0;
        std::vector<size_t> inner;
        for (int y = 1; y < H - 1; y++) for (int x = 1; x < W - 1; x++) {
            const size_t i = size_t(y * W + x); const Hit& h = ra.hits[i]; if (!h.box) continue;
            bool edge = false; for (int k : {-1, 1, -W, W}) { const Hit& q = ra.hits[i + size_t(k)]; if (q.box != h.box || dot(q.n, h.n) < .5) edge = true; }
            if (edge) continue;
            inner.push_back(i); n++; bad += dot({g[i * 4], g[i * 4 + 1], g[i * 4 + 2]}, h.n) < .99; known += meta[i * 4 + 1] > 127;
        }
        check(n > 10000 && bad == 0, "normal permukaan dari ray primer benar", fmt("%d salah dari %d", bad, n));
        check(known > n * 0.999, "material dikenali lewat struktur akselerasi", fmt("%.2f%%", 100. * known / n));
        int wrong = 0, tested = 0, shadowed = 0, k = 0;
        for (V3 dir : {V3{.45, .8, -.35}, V3{.5, .3, .6}, V3{-.7, .25, .3}, V3{.8, .18, -.2}, V3{.1, .4, .9}}) {
            Sun sn = sun; sn.dir = dir; const V3 l = norm(dir);
            submit(ra, ra, frame(cam, cam, v, v, 0, 0, sn, 200 + k++, rtFlags)); meta = r.readback(r.debugImage("meta"), 4);
            for (size_t i : inner) {
                const Hit& h = ra.hits[i]; const double ndl = dot(h.n, l); if (fabs(ndl) < .02) continue;
                const V3 q = cam.pos + ra.rel[i] + h.n * 0.01; const bool vis = ndl > 0 && !cast(world, q, l, 256, 3).box;
                bool stable = true; for (double dx : {-.04, .04}) for (double dz : {-.04, .04}) { const V3 t = fabs(h.n.y) > .5 ? V3{dx, 0, dz} : fabs(h.n.x) > .5 ? V3{0, dx, dz} : V3{dx, dz, 0}; if ((ndl > 0 && !cast(world, q + t, l, 256, 3).box) != vis) stable = false; }
                if (!stable) continue; // tepi bayangan bergantung pada offset ray
                tested++; shadowed += ndl > 0 && !vis; wrong += (meta[i * 4] > 127) != vis;
            }
        }
        check(shadowed > 10000 && wrong <= tested / 2000, "bayangan matahari sama dengan acuan CPU (5 arah)", fmt("%d salah dari %d, %d di antaranya dalam bayangan", wrong, tested, shadowed));
        for (int i = 0; i < 48; i++) { FrameUniforms f = frame(cam, cam, v, v, 0, 0, sun, 220 + i, rtFlags); f.ints[3] = i == 0; submit(ra, ra, f); }
    }
    {
        auto hist = readHalf(r, "historyLight", 4); auto acc = readHalf(r, "historySun", 2); std::mt19937 mt(3); std::uniform_real_distribution<double> U(0, 1);
        auto shade = [&](const Hit& h, V3 o, V3 d) { V3 li = sun.sky * (curve(1) * .6); const double ndl = dot(h.n, L); if (ndl > 0 && !cast(world, o + d * h.t + h.n * .01, L, 256, 3).box) li = li + sun.color * ndl; return linear(h.box->rgb) * (li + V3{1, 1, 1} * (h.box->emission / 15. * 2)); };
        // Acuan pantulan: lightmap LightTexture Minecraft (siang, sky 15, block 0) x arah sisi, lalu bayangan composite.
        auto seen = [&](const Hit& h, V3 o, V3 d) {
            const double side = h.n.y > .5 ? 1 : h.n.y < -.5 ? .5 : fabs(h.n.z) > .5 ? .8 : .6, dark = .6, bright = .5, f = dark * .95 + .05; double lm[3]; const double sky[3] = {dark + (1 - dark) * .35, dark + (1 - dark) * .35, 1};
            for (int k = 0; k < 3; k++) { double c = sky[k] * f; c = c + (.75 - c) * .04; const double g = 1 - pow(1 - c, 4); c = c + (g - c) * bright; c = c + (.75 - c) * .04; lm[k] = pow(c * side, 2.2); }
            const bool lit = dot(h.n, L) > 0 && !cast(world, o + d * h.t + h.n * .01, L, 256, 3).box; const double shadow = 1 - (lit ? 0 : .55 * sun.intensity); const V3 a = linear(h.box->rgb); return V3{a.x * lm[0] * shadow, a.y * lm[1] * shadow, a.z * lm[2] * shadow}; };
        double aoErr = 0, giErr = 0, giSum = 0, redNear = 0; int n = 0; float minLen = 99; std::vector<int> picks; std::uniform_int_distribution<int> px(6, W - 7), py(6, H - 7);
        while (picks.size() < 60) { const int x = px(mt), y = py(mt), i = y * W + x; const Hit& h = ra.hits[size_t(i)]; if (!h.box || h.box->layer == 2) continue; bool flat = true; for (int dy = -4; dy <= 4; dy++) for (int dx = -4; dx <= 4; dx++) { const Hit& q = ra.hits[size_t(i + dy * W + dx)]; if (q.box != h.box || dot(q.n, h.n) < .5) flat = false; } if (flat) picks.push_back(i); }
        for (int i : picks) {
            const Hit& h = ra.hits[size_t(i)]; const V3 p = cam.pos + ra.rel[size_t(i)] + h.n * .005; double ao = 0; V3 gi{0, 0, 0}; const int S = 3000;
            for (int s = 0; s < S; s++) { const double z = U(mt) * 2 - 1, a = U(mt) * 2 * M_PI, q = sqrt(std::max(0., 1 - z * z)); const V3 d = norm(h.n + V3{q * cos(a), q * sin(a), z}); const Hit b = cast(world, p, d, 32, 3); ao += b.box ? std::min(1., b.t / 2.5) : 1; if (b.box) gi = gi + shade(b, p, d); }
            ao /= S; gi = gi * (1. / S); V3 mg{0, 0, 0}; double ma = 0; int c = 0;
            for (int dy = -4; dy <= 4; dy++) for (int dx = -4; dx <= 4; dx++) { const size_t k = size_t(i + dy * W + dx); mg = mg + V3{hist[k * 4], hist[k * 4 + 1], hist[k * 4 + 2]}; ma += hist[k * 4 + 3]; c++; minLen = std::min(minLen, acc[k * 2 + 1]); }
            mg = mg * (1. / c); ma /= c; aoErr += fabs(ma - ao); const V3 e = mg - gi; giErr += (fabs(e.x) + fabs(e.y) + fabs(e.z)) / 3; giSum += (gi.x + gi.y + gi.z) / 3; n++;
            if (gi.x > gi.y * 1.5 && mg.x > mg.y * 1.3) redNear++;
        }
        check(aoErr / n < 0.03, "ambient occlusion cocok dengan Monte Carlo CPU", fmt("galat rata-rata %.4f", aoErr / n));
        check(giErr < giSum * 0.12, "pantulan difus (GI) cocok dengan Monte Carlo CPU", fmt("galat %.1f%% dari energi", 100 * giErr / giSum));
        check(redNear > 0, "warna dinding merah memantul ke sekitarnya", fmt("%d titik uji", int(redNear)));
        check(minLen >= 31, "akumulasi temporal mencapai batas history", fmt("%.0f frame", minLen));
        auto raw = readHalf(r, "rawLight", 4), fin = readHalf(r, "light", 4); double vr = 0, vf = 0; int m = 0;
        for (int i : picks) for (int d : {1, W}) { const auto k = size_t(i), l = size_t(i + d); vr += pow(raw[k * 4 + 3] - raw[l * 4 + 3], 2); vf += pow(fin[k * 4 + 3] - fin[l * 4 + 3], 2); m++; }
        check(vf < vr * 0.02, "denoiser menurunkan noise AO", fmt("varians %.5f -> %.6f", vr / m, vf / m));
        auto refl = readHalf(r, "reflection", 4); int water = 0, hitWhite = 0, whiteOk = 0, outside = 0;
        for (int i = 0; i < W * H; i++) { const Hit& h = ra.hits[size_t(i)]; const double w = refl[size_t(i) * 4 + 3]; if (h.box && h.box->layer == 2) { water += w > 0.015; const V3 d = norm(ra.rel[size_t(i)]); const Hit b = cast(world, cam.pos + ra.rel[size_t(i)] + V3{0, .01, 0}, {d.x, -d.y, d.z}, 192, 3); if (b.box && b.box->rgb == 0xF0F0F0 && b.t < 3) { hitWhite++; const V3 e = seen(b, cam.pos + ra.rel[size_t(i)], {d.x, -d.y, d.z}); if (fabs(refl[size_t(i) * 4] - e.x) < .1 * e.x + .01 && fabs(refl[size_t(i) * 4 + 2] - e.z) < .1 * e.z + .01) whiteOk++; } } else outside += w > 0; }
        check(water > 200 && outside == 0, "refleksi hanya pada permukaan air", fmt("%d piksel air", water));
        check(hitWhite > 50 && whiteOk > hitWhite * 0.85, "refleksi air menampilkan dinding di belakangnya", fmt("%d dari %d cocok", whiteOk, hitWhite));
        printf("       waktu di driver software (bukan ukuran FPS): trace %.1f ms, denoise %.1f ms\n", r.passMilliseconds(kPassTrace), r.passMilliseconds(kPassDenoise));
    }
    // --- 6. history hanya dipakai untuk permukaan yang memang terlihat di frame lalu ---
    {
        Cam far = cam; far.pos = {11.5, 68.2, 2.5}; far.yaw = 40; far.pitch = 30; const View w = makeView(far, 0, 0); const Raster rr = raster(world, far, w, false);
        submit(rr, rr, frame(far, cam, w, v, 0, 0, sun, 300, rtFlags)); auto acc = readHalf(r, "historySun", 2); int reused = 0, wrong = 0, fresh = 0;
        for (int i = 0; i < W * H; i++) {
            const Hit& h = rr.hits[size_t(i)]; if (!h.box) continue; if (acc[size_t(i) * 2 + 1] < 1.5f) { fresh++; continue; }
            reused++; const V3 old = rr.rel[size_t(i)] + (far.pos - cam.pos); const auto c = apply(v.vp, old); const double px = (c[0] / c[3] * .5 + .5) * W, py = (.5 - c[1] / c[3] * .5) * H; bool seen = false;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { const int x = int(floor(px)) + dx, y = int(floor(py)) + dy; if (c[3] <= 0 || x < 0 || y < 0 || x >= W || y >= H) continue; const Hit& q = ra.hits[size_t(y * W + x)]; if (q.box && dot(q.n, h.n) > .9 && fabs(q.t - sqrt(dot(old, old))) < .2 + .06 * q.t) seen = true; }
            wrong += !seen;
        }
        check(reused > 1000 && fresh > 1000 && wrong < reused / 200, "history hanya dipakai bila permukaan terlihat di frame lalu", fmt("%d dipakai ulang, %d baru, %d keliru", reused, fresh, wrong));
        FrameUniforms f = frame(far, far, w, w, 0, 0, sun, 301, rtFlags); f.ints[3] = 1; submit(rr, rr, f); acc = readHalf(r, "historySun", 2); float mx = 0; for (size_t i = 1; i < acc.size(); i += 2) mx = std::max(mx, acc[i]); check(mx <= 1, "tanda reset membuang seluruh history");
    }
    if (const char* out = getenv("RB_DUMP")) dump(r, world, sun, out);
    // --- 7. perubahan dunia terus-menerus ---
    {
        const uint64_t before = r.allocatedBytes(); std::uniform_int_distribution<int> R(-3, 3), C(0, 255);
        for (int i = 0; i < 160; i++) { std::vector<Box> rnd; for (int k = 0; k < 6; k++) { const double x = R(rng) * 16 + 2, z = R(rng) * 16 + 3; rnd.push_back({{x, 66, z}, {x + 3, 69, z + 2}, uint32_t(C(rng)) << 8, 0, k % 3, false}); } upload(r.scene(), rnd); if (i % 7 == 0) r.scene().removeSection({R(rng), 4, R(rng)}); if (i == 80) r.scene().clear(); submit(ra, ra, frame(cam, cam, v, v, 0, 0, sun, 400 + i, rtFlags), 4); }
        r.scene().clear(); upload(r.scene(), world); for (int i = 0; i < 12; i++) submit(ra, ra, frame(cam, cam, v, v, 0, 0, sun, 600 + i, rtFlags));
        const uint64_t after = r.allocatedBytes(); check(after < before + (1u << 20), "tidak ada kebocoran memori GPU setelah 160 frame perubahan", fmt("%.1f MB -> %.1f MB", before / 1048576., after / 1048576.));
        r.scene().clear(); submit(ra, ra, frame(cam, cam, v, v, 0, 0, sun, 700, rtFlags)); check(r.scene().sectionCount() == 0, "dunia kosong tetap aman dirender");
    }
    // --- 8. ganti ukuran berkali-kali dan resolusi aktif lebih kecil dari alokasi ---
    { bool ok = true; try { for (int i = 0; i < 6; i++) { TargetConfig c = cfg; c.maxRenderWidth = c.outputWidth = W + uint32_t(i % 3) * 64; c.rayTracing = i & 1; r.configure(c); submit(ra, ra, frame(cam, cam, v, v, 0, 0, sun, 800 + i, c.rayTracing ? rtFlags : 1)); } } catch (const std::exception& e) { ok = false; printf("%s\n", e.what()); } check(ok, "ganti ukuran layar berulang"); }
    { FrameUniforms f = frame(cam, cam, v, v, 0, 0, sun, 900, 1); bool threw = false; try { r.renderFrame(colorTex, W * 4, H, mainFbo, f, 0); } catch (const Error&) { threw = true; } check(threw, "ukuran di luar target ditolak, tidak menulis di luar batas"); }
    // --- 9. error OpenGL yang ditinggalkan Minecraft atau mod lain bukan kegagalan backend ini ---
    { glEnable(0xFFFF); bool ok = true; std::string why; try { r.configure(cfg); submit(ra, ra, frame(cam, cam, v, v, 0, 0, sun, 950, rtFlags)); } catch (const std::exception& e) { ok = false; why = e.what(); } check(ok, "error OpenGL lama dari luar tidak menggagalkan konfigurasi", why); }
    glFinish(); check(glGetError() == GL_NO_ERROR, "tidak ada error OpenGL sampai akhir");
    r.shutdown(); r.init(o); r.shutdown();
    check(VkContext::validationErrors() == 0, "nol error dari Vulkan validation layer (termasuk init ulang)", fmt("%d error", VkContext::validationErrors()));
    printf("\n%d lulus, %d gagal\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
