// SPDX-License-Identifier: MIT
#include "styles/StyleGL1.h"

#include <algorithm>
#include <cstddef>

namespace beyco {

bool StyleGL1::initialize(QOpenGLFunctions_3_3_Core& gl) {
    release(gl);

    gl.glGenVertexArrays(1, &m_vao);
    gl.glGenBuffers(1, &m_vbo);
    if (!m_vao || !m_vbo) {
        release(gl);
        return false;
    }

    gl.glBindVertexArray(m_vao);
    gl.glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    gl.glBufferData(GL_ARRAY_BUFFER,
                    static_cast<GLsizeiptr>(kMaxVertices * sizeof(GLVertex)),
                    nullptr,
                    GL_DYNAMIC_DRAW);

    gl.glEnableVertexAttribArray(0);
    gl.glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(GLVertex),
                             reinterpret_cast<void*>(offsetof(GLVertex, x)));

    gl.glEnableVertexAttribArray(1);
    gl.glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(GLVertex),
                             reinterpret_cast<void*>(offsetof(GLVertex, r)));

    gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
    gl.glBindVertexArray(0);
    return true;
}

void StyleGL1::release(QOpenGLFunctions_3_3_Core& gl) {
    if (m_vbo) {
        gl.glDeleteBuffers(1, &m_vbo);
        m_vbo = 0;
    }
    if (m_vao) {
        gl.glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }
}

void StyleGL1::render(QOpenGLFunctions_3_3_Core& gl,
                      const ShaderProgram& shader,
                      const RenderFrame& frame) {
    if (!m_vao || !m_vbo || !frame.levels || frame.width <= 0.0f || frame.height <= 0.0f) {
        return;
    }

    // Pure black background (opacity 20%..100%)
    const float bgA = std::clamp(frame.bgOpacity, 0.20f, 1.0f);
    gl.glClearColor(0.0f, 0.0f, 0.0f, bgA);
    gl.glClear(GL_COLOR_BUFFER_BIT);

    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float gap = std::min(3.0f, frame.width / 130.0f);
    const float barWidth = (frame.width - gap * static_cast<float>(count + 1)) / static_cast<float>(count);
    if (barWidth <= 0.0f) {
        return;
    }

    std::size_t vertexCount = 0;
    for (int i = 0; i < count; ++i) {
        const float level = std::clamp(frame.levels[i], 0.0f, 1.0f);
        const float barHeight = std::max(3.0f, level * frame.height * 0.92f);
        const float x = gap + static_cast<float>(i) * (barWidth + gap);
        const float y = frame.height - barHeight;

        const float red = 1.0f;
        const float green = 0.15f + level * 0.65f;
        const float blue = 0.015f;

        appendQuad(m_vertices, vertexCount,
                   x, y, x + barWidth, frame.height,
                   red, green, blue,
                   0.45f, 0.025f, 0.01f,
                   0.96f);
    }

    shader.bind(gl, frame.width, frame.height);
    gl.glEnable(GL_BLEND);
    gl.glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    gl.glBindVertexArray(m_vao);
    gl.glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    gl.glBufferSubData(GL_ARRAY_BUFFER, 0,
                       static_cast<GLsizeiptr>(vertexCount * sizeof(GLVertex)),
                       m_vertices.data());
    gl.glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertexCount));

    gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
    gl.glBindVertexArray(0);
    shader.unbind(gl);
}

} // namespace beyco
