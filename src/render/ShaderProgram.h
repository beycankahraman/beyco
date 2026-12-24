// SPDX-License-Identifier: MIT
#pragma once

#include <QOpenGLFunctions_3_3_Core>

namespace beyco {

struct GLVertex {
    float x;
    float y;
    float r;
    float g;
    float b;
    float a;
};

// Shared premultiplied-alpha 2D shader program for all Beyco OpenGL 3.3 styles.
class ShaderProgram {
public:
    ShaderProgram() = default;
    ~ShaderProgram() = default;

    bool initialize(QOpenGLFunctions_3_3_Core& gl);
    void release(QOpenGLFunctions_3_3_Core& gl);

    void bind(QOpenGLFunctions_3_3_Core& gl, float width, float height) const;
    void unbind(QOpenGLFunctions_3_3_Core& gl) const;

    bool isValid() const { return m_program != 0; }

private:
    static GLuint compile(QOpenGLFunctions_3_3_Core& gl, GLenum type, const char* source);

    GLuint m_program = 0;
    GLint m_resolutionLoc = -1;
};

} // namespace beyco
