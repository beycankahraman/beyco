// SPDX-License-Identifier: MIT
#include "styles/StyleGL2.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace beyco {

namespace {
constexpr float kAuroraPalette[8][3] = {
    {0.00f, 0.95f, 0.72f},
    {0.00f, 0.82f, 0.95f},
    {0.05f, 0.62f, 1.00f},
    {0.30f, 0.45f, 1.00f},
    {0.58f, 0.32f, 1.00f},
    {0.82f, 0.25f, 0.92f},
    {1.00f, 0.28f, 0.68f},
    {1.00f, 0.48f, 0.38f}
};
} // namespace

bool StyleGL2::initialize(QOpenGLFunctions_3_3_Core& gl) {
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
    m_time = 0.0f;
    return true;
}

void StyleGL2::release(QOpenGLFunctions_3_3_Core& gl) {
    if (m_vbo) {
        gl.glDeleteBuffers(1, &m_vbo);
        m_vbo = 0;
    }
    if (m_vao) {
        gl.glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }
}

void StyleGL2::render(QOpenGLFunctions_3_3_Core& gl,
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
    const float gap = std::min(4.0f, frame.width / (static_cast<float>(count) * 8.0f));
    const float barWidth = (frame.width - gap * static_cast<float>(count + 1)) / static_cast<float>(count);
    if (barWidth <= 0.0f) {
        return;
    }

    const float baseline = frame.height - 5.0f;
    m_time += frame.dtSeconds * 1.5f;

    std::size_t vertexCount = 0;
    for (int i = 0; i < count; ++i) {
        const float level = std::clamp(frame.levels[i], 0.0f, 1.0f);
        const float x = gap + static_cast<float>(i) * (barWidth + gap);
        const float barHeight = std::max(3.0f, level * frame.height * 0.88f);
        const float top = baseline - barHeight;

        const int colorIndex = std::min(7, (i * 8) / count);
        const float r = kAuroraPalette[colorIndex][0];
        const float g = kAuroraPalette[colorIndex][1];
        const float b = kAuroraPalette[colorIndex][2];

        // 1. Soft ambient glow
        appendQuad(m_vertices, vertexCount,
                   x - 2.0f, top - 2.5f,
                   x + barWidth + 2.0f, baseline + 1.5f,
                   r * 0.30f, g * 0.30f, b * 0.30f,
                   r * 0.08f, g * 0.08f, b * 0.08f,
                   0.35f);

        // 2. Main gradient bar
        appendQuad(m_vertices, vertexCount,
                   x, top,
                   x + barWidth, baseline,
                   std::min(1.0f, r * 1.25f + 0.12f),
                   std::min(1.0f, g * 1.25f + 0.12f),
                   std::min(1.0f, b * 1.25f + 0.12f),
                   r * 0.38f, g * 0.38f, b * 0.38f,
                   0.96f);

        // 3. Top highlight cap
        const float highlightH = std::max(2.0f, std::min(4.0f, barHeight * 0.12f));
        appendQuad(m_vertices, vertexCount,
                   x + 1.0f, top + 1.0f,
                   x + barWidth - 1.0f, std::min(baseline, top + highlightH + 1.0f),
                   0.88f, 1.0f, 1.0f,
                   r, g, b,
                   0.98f);

        // 4. Subtle animated vertical accent
        const float pulse = 0.5f + 0.5f * std::sin(m_time * 2.0f + static_cast<float>(i) * 0.18f);
        const float accentAlpha = 0.14f + pulse * 0.14f;
        if (barHeight > 10.0f) {
            appendQuad(m_vertices, vertexCount,
                       x + barWidth * 0.20f, top + 4.0f,
                       x + barWidth * 0.28f, baseline - 3.0f,
                       1.0f, 1.0f, 1.0f,
                       r * 0.25f, g * 0.25f, b * 0.25f,
                       accentAlpha);
        }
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
