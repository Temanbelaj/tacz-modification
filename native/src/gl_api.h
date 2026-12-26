#pragma once
// Pemuat fungsi OpenGL minimal. Deklarasi dibuat sendiri supaya tidak bergantung pada glext.h,
// karena MSVC tidak menyertakannya.
#include "common.h"

#ifdef _WIN32
#define RB_GLAPI __stdcall
#else
#define RB_GLAPI
#endif

namespace rb {

using GLenum = unsigned int;
using GLuint = unsigned int;
using GLint = int;
using GLsizei = int;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLuint64 = uint64_t;
using GLubyte = unsigned char;
using GLchar = char;

enum : GLenum {
    GL_TRIANGLES_ = 0x0004,
    GL_DEPTH_TEST_ = 0x0B71, GL_STENCIL_TEST_ = 0x0B90, GL_BLEND_ = 0x0BE2, GL_SCISSOR_TEST_ = 0x0C11,
    GL_CULL_FACE_ = 0x0B44, GL_COLOR_LOGIC_OP_ = 0x0BF2,
    GL_DEPTH_WRITEMASK_ = 0x0B72, GL_COLOR_WRITEMASK_ = 0x0C23, GL_VIEWPORT_ = 0x0BA2,
    GL_TEXTURE_2D_ = 0x0DE1, GL_TEXTURE_BINDING_2D_ = 0x8069, GL_TEXTURE0_ = 0x84C0,
    GL_ACTIVE_TEXTURE_ = 0x84E0, GL_SAMPLER_BINDING_ = 0x8919,
    GL_TEXTURE_MAG_FILTER_ = 0x2800, GL_TEXTURE_MIN_FILTER_ = 0x2801,
    GL_TEXTURE_WRAP_S_ = 0x2802, GL_TEXTURE_WRAP_T_ = 0x2803,
    GL_NEAREST_ = 0x2600, GL_CLAMP_TO_EDGE_ = 0x812F,
    GL_VENDOR_ = 0x1F00, GL_RENDERER_ = 0x1F01, GL_VERSION_ = 0x1F02, GL_EXTENSIONS_ = 0x1F03,
    GL_NUM_EXTENSIONS_ = 0x821D, GL_MAJOR_VERSION_ = 0x821B, GL_MINOR_VERSION_ = 0x821C,
    GL_FRAMEBUFFER_ = 0x8D40, GL_READ_FRAMEBUFFER_ = 0x8CA8, GL_DRAW_FRAMEBUFFER_ = 0x8CA9,
    GL_DRAW_FRAMEBUFFER_BINDING_ = 0x8CA6, GL_READ_FRAMEBUFFER_BINDING_ = 0x8CAA,
    GL_COLOR_ATTACHMENT0_ = 0x8CE0, GL_FRAMEBUFFER_COMPLETE_ = 0x8CD5,
    GL_CURRENT_PROGRAM_ = 0x8B8D, GL_VERTEX_ARRAY_BINDING_ = 0x85B5,
    GL_VERTEX_SHADER_ = 0x8B31, GL_FRAGMENT_SHADER_ = 0x8B30,
    GL_COMPILE_STATUS_ = 0x8B81, GL_LINK_STATUS_ = 0x8B82,
    GL_RGBA8_ = 0x8058, GL_RGBA16F_ = 0x881A, GL_R32F_ = 0x822E,
    // GL_EXT_memory_object / GL_EXT_semaphore
    GL_TEXTURE_TILING_EXT_ = 0x9580, GL_DEDICATED_MEMORY_OBJECT_EXT_ = 0x9581, GL_OPTIMAL_TILING_EXT_ = 0x9584,
    GL_HANDLE_TYPE_OPAQUE_FD_EXT_ = 0x9586, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT_ = 0x9587,
    GL_NUM_DEVICE_UUIDS_EXT_ = 0x9596, GL_DEVICE_UUID_EXT_ = 0x9597, GL_DRIVER_UUID_EXT_ = 0x9598,
    GL_DEVICE_LUID_EXT_ = 0x9599,
    GL_LAYOUT_GENERAL_EXT_ = 0x958D,
};

// nama, tipe hasil, argumen
#define RB_GL_CORE(X)                                                                                   \
    X(GetError, GLenum, ())                                                                             \
    X(GetString, const GLubyte*, (GLenum))                                                              \
    X(GetStringi, const GLubyte*, (GLenum, GLuint))                                                     \
    X(GetIntegerv, void, (GLenum, GLint*))                                                              \
    X(GetIntegeri_v, void, (GLenum, GLuint, GLint*))                                                    \
    X(GetBooleanv, void, (GLenum, GLboolean*))                                                          \
    X(IsEnabled, GLboolean, (GLenum))                                                                   \
    X(Enable, void, (GLenum))                                                                           \
    X(Disable, void, (GLenum))                                                                          \
    X(DepthMask, void, (GLboolean))                                                                     \
    X(ColorMask, void, (GLboolean, GLboolean, GLboolean, GLboolean))                                    \
    X(Viewport, void, (GLint, GLint, GLsizei, GLsizei))                                                 \
    X(GenTextures, void, (GLsizei, GLuint*))                                                            \
    X(DeleteTextures, void, (GLsizei, const GLuint*))                                                   \
    X(BindTexture, void, (GLenum, GLuint))                                                              \
    X(ActiveTexture, void, (GLenum))                                                                    \
    X(BindSampler, void, (GLuint, GLuint))                                                              \
    X(TexParameteri, void, (GLenum, GLenum, GLint))                                                     \
    X(GenFramebuffers, void, (GLsizei, GLuint*))                                                        \
    X(DeleteFramebuffers, void, (GLsizei, const GLuint*))                                               \
    X(BindFramebuffer, void, (GLenum, GLuint))                                                          \
    X(FramebufferTexture2D, void, (GLenum, GLenum, GLenum, GLuint, GLint))                              \
    X(CheckFramebufferStatus, GLenum, (GLenum))                                                         \
    X(GenVertexArrays, void, (GLsizei, GLuint*))                                                        \
    X(DeleteVertexArrays, void, (GLsizei, const GLuint*))                                               \
    X(BindVertexArray, void, (GLuint))                                                                  \
    X(CreateShader, GLuint, (GLenum))                                                                   \
    X(ShaderSource, void, (GLuint, GLsizei, const GLchar* const*, const GLint*))                        \
    X(CompileShader, void, (GLuint))                                                                    \
    X(GetShaderiv, void, (GLuint, GLenum, GLint*))                                                      \
    X(GetShaderInfoLog, void, (GLuint, GLsizei, GLsizei*, GLchar*))                                     \
    X(DeleteShader, void, (GLuint))                                                                     \
    X(CreateProgram, GLuint, ())                                                                        \
    X(AttachShader, void, (GLuint, GLuint))                                                             \
    X(LinkProgram, void, (GLuint))                                                                      \
    X(GetProgramiv, void, (GLuint, GLenum, GLint*))                                                     \
    X(GetProgramInfoLog, void, (GLuint, GLsizei, GLsizei*, GLchar*))                                    \
    X(DeleteProgram, void, (GLuint))                                                                    \
    X(UseProgram, void, (GLuint))                                                                       \
    X(GetUniformLocation, GLint, (GLuint, const GLchar*))                                               \
    X(Uniform1i, void, (GLint, GLint))                                                                  \
    X(DrawArrays, void, (GLenum, GLint, GLsizei))                                                       \
    X(Flush, void, ())                                                                                  \
    X(Finish, void, ())

#define RB_GL_MEMORY(X)                                                                                 \
    X(GetUnsignedBytevEXT, void, (GLenum, GLubyte*))                                                    \
    X(GetUnsignedBytei_vEXT, void, (GLenum, GLuint, GLubyte*))                                          \
    X(CreateMemoryObjectsEXT, void, (GLsizei, GLuint*))                                                 \
    X(DeleteMemoryObjectsEXT, void, (GLsizei, const GLuint*))                                           \
    X(MemoryObjectParameterivEXT, void, (GLuint, GLenum, const GLint*))                                 \
    X(TexStorageMem2DEXT, void, (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLuint, GLuint64))

#define RB_GL_SEMAPHORE(X)                                                                              \
    X(GenSemaphoresEXT, void, (GLsizei, GLuint*))                                                       \
    X(DeleteSemaphoresEXT, void, (GLsizei, const GLuint*))                                              \
    X(WaitSemaphoreEXT, void, (GLuint, GLuint, const GLuint*, GLuint, const GLuint*, const GLenum*))    \
    X(SignalSemaphoreEXT, void, (GLuint, GLuint, const GLuint*, GLuint, const GLuint*, const GLenum*))

#ifdef _WIN32
#define RB_GL_PLATFORM(X)                                                                               \
    X(ImportMemoryWin32HandleEXT, void, (GLuint, GLuint64, GLenum, void*))                              \
    X(ImportSemaphoreWin32HandleEXT, void, (GLuint, GLenum, void*))
#else
#define RB_GL_PLATFORM(X)                                                                               \
    X(ImportMemoryFdEXT, void, (GLuint, GLuint64, GLenum, GLint))                                       \
    X(ImportSemaphoreFdEXT, void, (GLuint, GLenum, GLint))
#endif

struct GlApi {
#define RB_DECL(name, ret, args) ret(RB_GLAPI* name) args = nullptr;
    RB_GL_CORE(RB_DECL)
    RB_GL_MEMORY(RB_DECL)
    RB_GL_SEMAPHORE(RB_DECL)
    RB_GL_PLATFORM(RB_DECL)
#undef RB_DECL

    std::string vendor, renderer, version;
    int major = 0, minor = 0;
    bool hasMemoryObject = false;  // termasuk varian win32/fd
    bool hasSemaphore = false;
    bool hasDeviceUuid = false;
    std::array<uint8_t, 16> deviceUuid{};
    std::array<uint8_t, 16> driverUuid{};
    bool hasLuid = false;
    std::array<uint8_t, 8> deviceLuid{};

    // Memerlukan konteks OpenGL aktif di thread pemanggil.
    void load();
    void throwOnError(const char* where) const;
    // Membuang error yang sudah ada sebelum kode ini berjalan, supaya tidak dikira kesalahan sendiri.
    void discardForeignErrors(const char* before) const;
};

// Menyimpan state OpenGL yang disentuh kode native lalu mengembalikannya, karena Minecraft
// menyimpan salinan state di GlStateManager dan akan rusak kalau state diubah diam-diam.
class GlStateGuard {
public:
    explicit GlStateGuard(const GlApi& gl);
    ~GlStateGuard();
    GlStateGuard(const GlStateGuard&) = delete;
    GlStateGuard& operator=(const GlStateGuard&) = delete;

private:
    const GlApi& gl_;
    GLint program_, vao_, drawFbo_, readFbo_, active_, texture0_, sampler0_, viewport_[4];
    GLboolean depthTest_, stencil_, blend_, scissor_, cull_, logicOp_, depthMask_, colorMask_[4];
};

}  // namespace rb
