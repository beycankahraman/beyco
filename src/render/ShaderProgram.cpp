// SPDX-License-Identifier: MIT
#include "render/ShaderProgram.h"

namespace beyco {

namespace {

constexpr const char* kVertexShader = R"(#version 330 core
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec4 aColor;

out vec4 vColor;
uniform vec2 uResolution;

void main() {
    vec2 pos;
    pos.x = (aPosition.x / uResolution.x) * 2.0 - 1.0;
    pos.y = 1.0 - (aPosition.y / uResolution.y) * 2.0;
    gl_Position = vec4(pos, 0.0, 1.0);
    vColor = aColor;
}
)";

// Premultiplied alpha output ensures crisp compositing on transparent Wayland surfaces
// from 0% background opacity up to 90% opacity.
constexpr const char* kFragmentShader = R"(#version 330 core
in vec4 vColor;
out vec4 FragColor;

void main() {
    FragColor = vec4(vColor.rgb * vColor.a, vColor.a);
}
)";

} // namespace

GLuint ShaderProgram::compile(QOpenGLFunctions_3_3_Core& gl, GLenum type, const char* source) {
    GLuint shader = gl.glCreateShader(type);
    if (!shader) return 0;
    gl.glShaderSource(shader, 1, &source, nullptr);
    gl.glCompileShader(shader);

    GLint ok = GL_FALSE;
    gl.glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        gl.glDeleteShader(shader);
        return 0;
    }
    return shader;
}

bool ShaderProgram::initialize(QOpenGLFunctions_3_3_Core& gl) {
    release(gl);

    GLuint vs = compile(gl, GL_VERTEX_SHADER, kVertexShader);
    if (!vs) return false;

    GLuint fs = compile(gl, GL_FRAGMENT_SHADER, kFragmentShader);
    if (!fs) {
        gl.glDeleteShader(vs);
        return false;
    }

    m_program = gl.glCreateProgram();
    if (!m_program) {
        gl.glDeleteShader(vs);
        gl.glDeleteShader(fs);
        return false;
    }

    gl.glAttachShader(m_program, vs);
    gl.glAttachShader(m_program, fs);
    gl.glLinkProgram(m_program);

    GLint linked = GL_FALSE;
    gl.glGetProgramiv(m_program, GL_LINK_STATUS, &linked);
    gl.glDeleteShader(vs);
    gl.glDeleteShader(fs);

    if (!linked) {
        release(gl);
        return false;
    }

    m_resolutionLoc = gl.glGetUniformLocation(m_program, "uResolution");
    if (m_resolutionLoc < 0) {
        release(gl);
        return false;
    }

    return true;
}

void ShaderProgram::release(QOpenGLFunctions_3_3_Core& gl) {
    if (m_program) {
        gl.glDeleteProgram(m_program);
        m_program = 0;
    }
    m_resolutionLoc = -1;
}

void ShaderProgram::bind(QOpenGLFunctions_3_3_Core& gl, float width, float height) const {
    gl.glUseProgram(m_program);
    gl.glUniform2f(m_resolutionLoc, width, height);
}

void ShaderProgram::unbind(QOpenGLFunctions_3_3_Core& gl) const {
    gl.glUseProgram(0);
}

} // namespace beyco
