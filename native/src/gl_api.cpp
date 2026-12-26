#include "gl_api.h"

#include <cstdio>
#include <cstring>

#ifndef _WIN32
#include <dlfcn.h>
#endif

namespace rb {

namespace {

using AnyProc = void (*)();

AnyProc lookup(const char* name) {
#ifdef _WIN32
    static HMODULE module = GetModuleHandleW(L"opengl32.dll");
    if (!module) module = LoadLibraryW(L"opengl32.dll");
    if (!module) return nullptr;
    using WglGet = PROC(WINAPI*)(LPCSTR);
    static auto wglGet = reinterpret_cast<WglGet>(reinterpret_cast<void*>(GetProcAddress(module, "wglGetProcAddress")));
    PROC p = wglGet ? wglGet(name) : nullptr;
    auto v = reinterpret_cast<intptr_t>(p);
    if (v == 0 || v == 1 || v == 2 || v == 3 || v == -1) p = GetProcAddress(module, name);  // fungsi GL 1.1
    return reinterpret_cast<AnyProc>(p);
#else
    using Get = AnyProc (*)(const char*);
    static Get get = [] {
        void* lib = dlopen("libGLX.so.0", RTLD_LAZY | RTLD_GLOBAL);
        if (!lib) lib = dlopen("libGL.so.1", RTLD_LAZY | RTLD_GLOBAL);
        return lib ? reinterpret_cast<Get>(dlsym(lib, "glXGetProcAddressARB")) : nullptr;
    }();
    return get ? get(name) : nullptr;
#endif
}

template <typename F>
void assign(F& target, const char* name) {
    target = reinterpret_cast<F>(lookup(name));
}

}  // namespace

void GlApi::load() {
#define RB_LOAD(name, ret, args) assign(name, "gl" #name);
    RB_GL_CORE(RB_LOAD)
#undef RB_LOAD
    if (!GetString || !GetString(GL_VERSION_)) throw Error("tidak ada konteks OpenGL aktif di thread ini");
#define RB_REQUIRE(name, ret, args) \
    if (!name) throw Error("fungsi OpenGL tidak ditemukan: gl" #name);
    RB_GL_CORE(RB_REQUIRE)
#undef RB_REQUIRE

    auto text = [this](GLenum e) {
        const GLubyte* s = GetString(e);
        return std::string(s ? reinterpret_cast<const char*>(s) : "");
    };
    vendor = text(GL_VENDOR_);
    renderer = text(GL_RENDERER_);
    version = text(GL_VERSION_);
    GetIntegerv(GL_MAJOR_VERSION_, &major);
    GetIntegerv(GL_MINOR_VERSION_, &minor);

    bool memory = false, memoryPlatform = false, semaphore = false, semaphorePlatform = false, luid = false;
    GLint count = 0;
    GetIntegerv(GL_NUM_EXTENSIONS_, &count);
    for (GLint i = 0; i < count; i++) {
        const char* e = reinterpret_cast<const char*>(GetStringi(GL_EXTENSIONS_, static_cast<GLuint>(i)));
        if (!e) continue;
        if (!strcmp(e, "GL_EXT_memory_object")) memory = true;
        if (!strcmp(e, "GL_EXT_semaphore")) semaphore = true;
#ifdef _WIN32
        if (!strcmp(e, "GL_EXT_memory_object_win32")) memoryPlatform = luid = true;
        if (!strcmp(e, "GL_EXT_semaphore_win32")) semaphorePlatform = luid = true;
#else
        if (!strcmp(e, "GL_EXT_memory_object_fd")) memoryPlatform = true;
        if (!strcmp(e, "GL_EXT_semaphore_fd")) semaphorePlatform = true;
#endif
    }
#define RB_LOAD(name, ret, args) assign(name, "gl" #name);
    RB_GL_MEMORY(RB_LOAD)
    RB_GL_SEMAPHORE(RB_LOAD)
    RB_GL_PLATFORM(RB_LOAD)
#undef RB_LOAD

#ifdef _WIN32
    const bool importMemory = ImportMemoryWin32HandleEXT != nullptr;
    const bool importSemaphore = ImportSemaphoreWin32HandleEXT != nullptr;
#else
    const bool importMemory = ImportMemoryFdEXT != nullptr;
    const bool importSemaphore = ImportSemaphoreFdEXT != nullptr;
#endif
    hasMemoryObject = memory && memoryPlatform && importMemory && CreateMemoryObjectsEXT && TexStorageMem2DEXT &&
                      MemoryObjectParameterivEXT && DeleteMemoryObjectsEXT;
    hasSemaphore = semaphore && semaphorePlatform && importSemaphore && GenSemaphoresEXT && WaitSemaphoreEXT &&
                   SignalSemaphoreEXT && DeleteSemaphoresEXT;

    while (GetError() != 0) {}
    if ((memory || semaphore) && GetUnsignedBytei_vEXT && GetUnsignedBytevEXT) {
        GLint devices = 0;
        GetIntegerv(GL_NUM_DEVICE_UUIDS_EXT_, &devices);
        if (devices > 0) GetUnsignedBytei_vEXT(GL_DEVICE_UUID_EXT_, 0, deviceUuid.data());
        GetUnsignedBytevEXT(GL_DRIVER_UUID_EXT_, driverUuid.data());
        hasDeviceUuid = devices > 0 && GetError() == 0;
        if (luid) {
            GetUnsignedBytevEXT(GL_DEVICE_LUID_EXT_, deviceLuid.data());
            hasLuid = GetError() == 0;
        }
        while (GetError() != 0) {}
    }
}

void GlApi::throwOnError(const char* where) const {
    GLenum e = GetError();
    if (e == 0) return;
    char text[96];
    snprintf(text, sizeof text, "OpenGL error 0x%04X di %s", e, where);
    while (GetError() != 0) {}
    throw Error(text);
}

void GlApi::discardForeignErrors(const char* before) const {
    // Dibatasi: konteks yang hilang bisa mengembalikan error terus-menerus.
    for (int i = 0; i < 16; i++) {
        GLenum e = GetError();
        if (e == 0) return;
        logLine("error OpenGL 0x%04X sudah ada sebelum %s (dari Minecraft atau mod lain), diabaikan", e, before);
    }
}

GlStateGuard::GlStateGuard(const GlApi& gl) : gl_(gl) {
    gl.GetIntegerv(GL_CURRENT_PROGRAM_, &program_);
    gl.GetIntegerv(GL_VERTEX_ARRAY_BINDING_, &vao_);
    gl.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING_, &drawFbo_);
    gl.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING_, &readFbo_);
    gl.GetIntegerv(GL_ACTIVE_TEXTURE_, &active_);
    gl.ActiveTexture(GL_TEXTURE0_);
    gl.GetIntegerv(GL_TEXTURE_BINDING_2D_, &texture0_);
    gl.GetIntegerv(GL_SAMPLER_BINDING_, &sampler0_);
    gl.GetIntegerv(GL_VIEWPORT_, viewport_);
    depthTest_ = gl.IsEnabled(GL_DEPTH_TEST_);
    stencil_ = gl.IsEnabled(GL_STENCIL_TEST_);
    blend_ = gl.IsEnabled(GL_BLEND_);
    scissor_ = gl.IsEnabled(GL_SCISSOR_TEST_);
    cull_ = gl.IsEnabled(GL_CULL_FACE_);
    logicOp_ = gl.IsEnabled(GL_COLOR_LOGIC_OP_);
    gl.GetBooleanv(GL_DEPTH_WRITEMASK_, &depthMask_);
    gl.GetBooleanv(GL_COLOR_WRITEMASK_, colorMask_);

    gl.Disable(GL_DEPTH_TEST_);
    gl.Disable(GL_STENCIL_TEST_);
    gl.Disable(GL_BLEND_);
    gl.Disable(GL_SCISSOR_TEST_);
    gl.Disable(GL_CULL_FACE_);
    gl.Disable(GL_COLOR_LOGIC_OP_);
    gl.DepthMask(0);
    gl.ColorMask(1, 1, 1, 1);
    gl.BindSampler(0, 0);
}

GlStateGuard::~GlStateGuard() {
    auto set = [this](GLenum cap, GLboolean on) { on ? gl_.Enable(cap) : gl_.Disable(cap); };
    set(GL_DEPTH_TEST_, depthTest_);
    set(GL_STENCIL_TEST_, stencil_);
    set(GL_BLEND_, blend_);
    set(GL_SCISSOR_TEST_, scissor_);
    set(GL_CULL_FACE_, cull_);
    set(GL_COLOR_LOGIC_OP_, logicOp_);
    gl_.DepthMask(depthMask_);
    gl_.ColorMask(colorMask_[0], colorMask_[1], colorMask_[2], colorMask_[3]);
    gl_.Viewport(viewport_[0], viewport_[1], viewport_[2], viewport_[3]);
    gl_.UseProgram(static_cast<GLuint>(program_));
    gl_.BindVertexArray(static_cast<GLuint>(vao_));
    gl_.BindFramebuffer(GL_DRAW_FRAMEBUFFER_, static_cast<GLuint>(drawFbo_));
    gl_.BindFramebuffer(GL_READ_FRAMEBUFFER_, static_cast<GLuint>(readFbo_));
    gl_.ActiveTexture(GL_TEXTURE0_);
    gl_.BindTexture(GL_TEXTURE_2D_, static_cast<GLuint>(texture0_));
    gl_.BindSampler(0, static_cast<GLuint>(sampler0_));
    gl_.ActiveTexture(static_cast<GLenum>(active_));
}

}  // namespace rb
