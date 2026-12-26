// Jembatan JNI. Semua fungsi dipanggil dari Render thread Minecraft, dengan konteks OpenGL aktif.
// Exception C++ tidak boleh melewati batas JNI, jadi setiap fungsi menangkapnya dan
// mengembalikan pesan kesalahan ke Java.
#include <jni.h>

#include <memory>
#include <sstream>

#include "renderer.h"

using namespace rb;

namespace {

constexpr jint kAbiVersion = 1;
std::unique_ptr<Renderer> g_renderer;
std::string g_lastError;

std::string text(JNIEnv* env, jstring s) {
    if (!s) return {};
    const char* c = env->GetStringUTFChars(s, nullptr);
    std::string out = c ? c : "";
    if (c) env->ReleaseStringUTFChars(s, c);
    return out;
}

jstring failure(JNIEnv* env, const char* where, const std::string& what) {
    g_lastError = std::string(where) + ": " + what;
    logLine("GAGAL %s", g_lastError.c_str());
    return env->NewStringUTF(g_lastError.c_str());
}

template <typename F>
jstring guarded(JNIEnv* env, const char* where, F&& body) {
    try {
        body();
        return nullptr;
    } catch (const std::exception& e) {
        return failure(env, where, e.what());
    } catch (...) {
        return failure(env, where, "kesalahan tidak dikenal");
    }
}

Renderer& renderer() {
    if (!g_renderer || !g_renderer->initialized()) throw Error("library native belum diinisialisasi");
    return *g_renderer;
}

}  // namespace

#define RB_JNI(ret, name) extern "C" JNIEXPORT ret JNICALL Java_id_fathi_raybridge_nativebridge_NativeBridge_##name

RB_JNI(jint, abiVersion)(JNIEnv*, jclass) { return kAbiVersion; }

RB_JNI(jstring, init)(JNIEnv* env, jclass, jstring dataDir, jstring dllDir, jint flags) {
    return guarded(env, "init", [&] {
        InitOptions o;
        o.paths.dataDir = text(env, dataDir);
        o.paths.dllDir = text(env, dllDir);
        o.validation = (flags & 1) != 0;
        o.forceCpuSync = (flags & 2) != 0;
        openLog(o.paths.dataDir + "/raybridge-native.log");
        if (!g_renderer) g_renderer = std::make_unique<Renderer>();
        g_renderer->init(o);
    });
}

RB_JNI(void, shutdown)(JNIEnv* env, jclass) {
    guarded(env, "shutdown", [&] { g_renderer.reset(); });
}

// Baris "kunci=nilai", supaya Java tidak perlu parser khusus.
RB_JNI(jstring, report)(JNIEnv* env, jclass) {
    std::ostringstream o;
    o << "ngxCompiled=" << Dlss::compiledIn() << "\n";
    if (g_renderer && g_renderer->initialized()) {
        const DeviceInfo& d = g_renderer->context().info;
        const GlApi& gl = g_renderer->gl();
        o << "gpu=" << d.name << "\ndriver=" << d.driver << "\nvulkan=" << VK_API_VERSION_MAJOR(d.apiVersion) << "."
          << VK_API_VERSION_MINOR(d.apiVersion) << "\nopengl=" << gl.version << "\nvramMb="
          << (d.deviceLocalBytes >> 20) << "\nexternalMemory=" << d.externalMemory << "\nexternalSemaphore="
          << d.externalSemaphore << "\nrayQuery=" << d.rayQuery << "\ncpuSync=" << g_renderer->cpuSync()
          << "\ndlss=" << g_renderer->dlss().available() << "\ndlssReason=" << g_renderer->dlss().reason() << "\n";
    }
    if (!g_lastError.empty()) o << "lastError=" << g_lastError << "\n";
    return env->NewStringUTF(o.str().c_str());
}

RB_JNI(jintArray, dlssSizes)(JNIEnv* env, jclass, jint outW, jint outH, jint mode) {
    DlssSizes s;
    bool ok = false;
    guarded(env, "dlssSizes", [&] {
        if (mode < 0 || mode > int(DlssMode::Dlaa)) throw Error("mode DLSS tidak dikenal");
        ok = renderer().dlss().optimalSizes(uint32_t(outW), uint32_t(outH), DlssMode(mode), s);
    });
    if (!ok) return nullptr;
    const jint v[6] = {jint(s.width),     jint(s.height),   jint(s.minWidth),
                       jint(s.minHeight), jint(s.maxWidth), jint(s.maxHeight)};
    jintArray a = env->NewIntArray(6);
    if (a) env->SetIntArrayRegion(a, 0, 6, v);
    return a;
}

RB_JNI(jstring, configure)(JNIEnv* env, jclass, jint maxW, jint maxH, jint outW, jint outH, jint mode, jint flags) {
    return guarded(env, "configure", [&] {
        TargetConfig c;
        c.maxRenderWidth = uint32_t(maxW);
        c.maxRenderHeight = uint32_t(maxH);
        c.outputWidth = uint32_t(outW);
        c.outputHeight = uint32_t(outH);
        c.mode = DlssMode(mode);
        c.dlss = (flags & 1) != 0;
        c.rayTracing = (flags & 2) != 0;
        renderer().configure(c);
    });
}

RB_JNI(void, releaseTargets)(JNIEnv* env, jclass) {
    guarded(env, "releaseTargets", [&] {
        if (g_renderer && g_renderer->initialized()) g_renderer->releaseTargets();
    });
}

RB_JNI(jstring, captureDepth)(JNIEnv* env, jclass, jint stage, jint texture, jint w, jint h) {
    return guarded(env, "captureDepth", [&] {
        Renderer& r = renderer();
        const auto tex = GLuint(texture);
        if (stage == 0) r.captureStaticDepth(tex, uint32_t(w), uint32_t(h));
        else if (stage == 1) r.captureWorldDepth(tex, uint32_t(w), uint32_t(h));
        else r.captureHandDepth(tex, uint32_t(w), uint32_t(h));
    });
}

RB_JNI(jstring, renderFrame)(JNIEnv* env, jclass, jint color, jint w, jint h, jint targetFbo, jobject frame,
                             jint maxBuilds) {
    return guarded(env, "renderFrame", [&] {
        const auto* in = static_cast<const FrameUniforms*>(env->GetDirectBufferAddress(frame));
        if (!in || env->GetDirectBufferCapacity(frame) < jlong(sizeof(FrameUniforms))) {
            throw Error("buffer frame bukan direct buffer atau terlalu kecil");
        }
        renderer().renderFrame(GLuint(color), uint32_t(w), uint32_t(h), GLuint(targetFbo), *in,
                               uint32_t(maxBuilds < 0 ? 0 : maxBuilds));
    });
}

RB_JNI(jstring, setSection)(JNIEnv* env, jclass, jint x, jint y, jint z, jint solid, jint foliage, jint water,
                            jobject quads, jobject lights) {
    return guarded(env, "setSection", [&] {
        if (solid < 0 || foliage < 0 || water < 0) throw Error("jumlah quad negatif");
        const jlong total = jlong(solid) + foliage + water;
        const auto* q = static_cast<const PackedQuad*>(env->GetDirectBufferAddress(quads));
        const auto* l = static_cast<const uint8_t*>(env->GetDirectBufferAddress(lights));
        if (!q || !l || env->GetDirectBufferCapacity(quads) < total * jlong(sizeof(PackedQuad)) ||
            env->GetDirectBufferCapacity(lights) < total) {
            throw Error("buffer section bukan direct buffer atau terlalu kecil");
        }
        const uint32_t counts[RtScene::kLayers] = {uint32_t(solid), uint32_t(foliage), uint32_t(water)};
        renderer().scene().setSection({x, y, z}, q, l, counts);
    });
}

RB_JNI(void, removeSection)(JNIEnv*, jclass, jint x, jint y, jint z) {
    if (g_renderer && g_renderer->initialized()) g_renderer->scene().removeSection({x, y, z});
}

RB_JNI(void, clearScene)(JNIEnv*, jclass) {
    if (g_renderer && g_renderer->initialized()) g_renderer->scene().clear();
}

// [0..5] = waktu GPU per pass (ms), lalu section, section antre, segitiga, byte AS, byte total, byte DLSS.
RB_JNI(jdoubleArray, stats)(JNIEnv* env, jclass) {
    jdouble v[kPassCount + 6] = {};
    if (g_renderer && g_renderer->initialized()) {
        Renderer& r = *g_renderer;
        for (int i = 0; i < kPassCount; i++) v[i] = r.passMilliseconds(i);
        v[kPassCount] = jdouble(r.scene().sectionCount());
        v[kPassCount + 1] = jdouble(r.scene().pendingCount());
        v[kPassCount + 2] = jdouble(r.scene().triangleCount());
        v[kPassCount + 3] = jdouble(r.scene().accelBytes());
        v[kPassCount + 4] = jdouble(r.allocatedBytes());
        v[kPassCount + 5] = jdouble(r.dlss().vramBytes());
    }
    jdoubleArray a = env->NewDoubleArray(kPassCount + 6);
    if (a) env->SetDoubleArrayRegion(a, 0, kPassCount + 6, v);
    return a;
}
