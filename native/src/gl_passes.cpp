#include "gl_passes.h"

#include "generated/gl_shaders.h"

namespace rb {

namespace {

GLuint compile(const GlApi& gl, GLenum stage, const char* source) {
    GLuint s = gl.CreateShader(stage);
    gl.ShaderSource(s, 1, &source, nullptr);
    gl.CompileShader(s);
    GLint ok = 0;
    gl.GetShaderiv(s, GL_COMPILE_STATUS_, &ok);
    if (!ok) {
        char log[1024] = {};
        gl.GetShaderInfoLog(s, sizeof log - 1, nullptr, log);
        gl.DeleteShader(s);
        throw Error(std::string("shader OpenGL gagal dikompilasi: ") + log);
    }
    return s;
}

}  // namespace

void GlPasses::init(const GlApi& gl) {
    const char* fragments[kCount] = {kGlCopyColorFrag, kGlCopyDepthFrag, kGlMarkHandFrag};
    GLuint vs = compile(gl, GL_VERTEX_SHADER_, kGlFullscreenVert);
    for (int i = 0; i < kCount; i++) {
        GLuint fs = compile(gl, GL_FRAGMENT_SHADER_, fragments[i]);
        GLuint p = gl.CreateProgram();
        gl.AttachShader(p, vs);
        gl.AttachShader(p, fs);
        gl.LinkProgram(p);
        gl.DeleteShader(fs);
        GLint ok = 0;
        gl.GetProgramiv(p, GL_LINK_STATUS_, &ok);
        if (!ok) {
            char log[1024] = {};
            gl.GetProgramInfoLog(p, sizeof log - 1, nullptr, log);
            throw Error(std::string("program OpenGL gagal ditautkan: ") + log);
        }
        auto& prog = programs_[size_t(i)];
        prog.id = p;
        prog.source = gl.GetUniformLocation(p, "uSource");
        prog.height = gl.GetUniformLocation(p, "uHeight");
    }
    gl.DeleteShader(vs);
    gl.GenVertexArrays(1, &vao_);
    gl.throwOnError("GlPasses::init");
}

void GlPasses::destroy(const GlApi& gl) {
    for (auto& p : programs_) {
        if (p.id) gl.DeleteProgram(p.id);
        p = {};
    }
    if (vao_) gl.DeleteVertexArrays(1, &vao_);
    vao_ = 0;
}

void GlPasses::run(const GlApi& gl, Kind kind, GLuint source, GLuint targetFbo, uint32_t w, uint32_t h) const {
    const Program& p = programs_[size_t(kind)];
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER_, targetFbo);
    gl.Viewport(0, 0, int(w), int(h));
    gl.UseProgram(p.id);
    gl.ActiveTexture(GL_TEXTURE0_);
    gl.BindTexture(GL_TEXTURE_2D_, source);
    gl.Uniform1i(p.source, 0);
    gl.Uniform1i(p.height, int(h));
    gl.BindVertexArray(vao_);
    gl.DrawArrays(GL_TRIANGLES_, 0, 3);
}

}  // namespace rb
