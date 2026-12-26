#pragma once
#include "gl_api.h"

namespace rb {

// Pass layar penuh di sisi OpenGL: menyalin buffer Minecraft ke memori bersama dan sebaliknya.
class GlPasses {
public:
    void init(const GlApi& gl);
    void destroy(const GlApi& gl);

    enum Kind { CopyColor, CopyDepth, MarkHand, kCount };
    // source memakai konvensi OpenGL (baris 0 = bawah); hasilnya dibalik.
    void run(const GlApi& gl, Kind kind, GLuint source, GLuint targetFbo, uint32_t w, uint32_t h) const;

private:
    struct Program {
        GLuint id = 0;
        GLint source = -1, height = -1;
    };
    std::array<Program, kCount> programs_{};
    GLuint vao_ = 0;
};

}  // namespace rb
