// SPDX-License-Identifier: MIT
#include "styles/StyleGL3.h"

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

bool StyleGL3::initialize(QOpenGLFunctions_3_3_Core& gl) {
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
                    static_cast<GLsizeiptr>(kTotalMaxVertices * sizeof(GLVertex)),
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

void StyleGL3::release(QOpenGLFunctions_3_3_Core& gl) {
    if (m_vbo) {
        gl.glDeleteBuffers(1, &m_vbo);
        m_vbo = 0;
    }
    if (m_vao) {
        gl.glDeleteVertexArrays(1, &m_vao);
        m_vao = 0;
    }
}

void StyleGL3::render(QOpenGLFunctions_3_3_Core& gl,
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
    const float gap = std::max(1.5f, frame.width * 0.0022f);
    const float sidePad = gap;
    const float barWidth = (frame.width - sidePad * 2.0f - gap * static_cast<float>(count - 1)) /
                           static_cast<float>(count);
    if (barWidth <= 0.0f) {
        return;
    }

    const float baseline = frame.height - 4.0f;
    const float maxBarHeight = frame.height * 0.82f;
    m_time += frame.dtSeconds * 1.5f;

    std::size_t glowCount = 0;
    std::size_t bodyCount = 0;

    for (int i = 0; i < count; ++i) {
        const float level = std::clamp(frame.levels[i], 0.0f, 1.0f);
        const float x = sidePad + static_cast<float>(i) * (barWidth + gap);
        const float barHeight = std::clamp(level * maxBarHeight, 3.0f, maxBarHeight);
        const float top = baseline - barHeight;

        const int colorIndex = std::min(7, (i * 8) / count);
        const float r = kAuroraPalette[colorIndex][0];
        const float g = kAuroraPalette[colorIndex][1];
        const float b = kAuroraPalette[colorIndex][2];

        const float pulse = 0.5f + 0.5f * std::sin(m_time * 2.2f + static_cast<float>(i) * 0.24f);
        const float borderW = std::min(1.2f, barWidth * 0.08f);
        const float innerLeft = x + borderW;
        const float innerRight = x + barWidth - borderW;

        // 1. Three-layer outer neon glow (batched)
        const float glowW = std::max(2.5f, barWidth * 0.22f);
        const float glowH = std::max(3.0f, barWidth * 0.16f);

        appendQuad(m_glowVertices, glowCount,
                   x - glowW, top - glowH,
                   x + barWidth + glowW, baseline + glowH,
                   r * 0.45f, g * 0.45f, b * 0.45f,
                   r * 0.10f, g * 0.10f, b * 0.10f,
                   0.14f);

        appendQuad(m_glowVertices, glowCount,
                   x - glowW * 0.55f, top - glowH * 0.55f,
                   x + barWidth + glowW * 0.55f, baseline + glowH * 0.55f,
                   r * 0.65f, g * 0.65f, b * 0.65f,
                   r * 0.18f, g * 0.18f, b * 0.18f,
                   0.20f);

        appendQuad(m_glowVertices, glowCount,
                   x - glowW * 0.20f, top - glowH * 0.20f,
                   x + barWidth + glowW * 0.20f, baseline + glowH * 0.20f,
                   r * 0.85f, g * 0.85f, b * 0.85f,
                   r * 0.25f, g * 0.25f, b * 0.25f,
                   0.25f);

        // 2. Dark crisp border
        appendQuad(m_bodyVertices, bodyCount,
                   x, top, x + barWidth, baseline,
                   0.012f, 0.022f, 0.042f,
                   0.005f, 0.010f, 0.022f,
                   0.95f);

        if (innerRight > innerLeft) {
            // 3. Main gradient body
            appendQuad(m_bodyVertices, bodyCount,
                       innerLeft, top + borderW,
                       innerRight, baseline - borderW,
                       std::min(1.0f, r * 1.25f),
                       std::min(1.0f, g * 1.25f),
                       std::min(1.0f, b * 1.25f),
                       r * 0.55f, g * 0.55f, b * 0.55f,
                       0.98f);

            // 4. Top neon highlight cap
            const float capH = std::clamp(barHeight * 0.055f, 1.5f, 4.5f);
            appendQuad(m_bodyVertices, bodyCount,
                       innerLeft, top + borderW,
                       innerRight, std::min(baseline - borderW, top + borderW + capH),
                       std::min(1.0f, r * 1.5f + 0.15f),
                       std::min(1.0f, g * 1.5f + 0.15f),
                       std::min(1.0f, b * 1.5f + 0.15f),
                       r * 0.85f, g * 0.85f, b * 0.85f,
                       1.0f);

            // 5. Animated sweeping internal light highlight
            const float hlW = std::max(1.0f, barWidth * 0.10f);
            float hlX = innerLeft + (innerRight - innerLeft) * (0.15f + pulse * 0.70f);
            hlX = std::min(hlX, innerRight - hlW);
            if (hlX >= innerLeft && barHeight > 12.0f) {
                appendQuad(m_bodyVertices, bodyCount,
                           hlX, top + capH + barHeight * 0.12f,
                           hlX + hlW, baseline - barHeight * 0.12f,
                           1.0f, 1.0f, 1.0f,
                           r * 0.35f, g * 0.35f, b * 0.35f,
                           0.20f);
            }
        }
    }

    // Only 2 draw calls total per frame (1 additive glow pass + 1 bar body pass)!
    shader.bind(gl, frame.width, frame.height);
    gl.glBindVertexArray(m_vao);
    gl.glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    gl.glEnable(GL_BLEND);

    if (glowCount > 0) {
        // Additive neon glow compatible with transparent Wayland alpha channel
        gl.glBlendFunc(GL_ONE, GL_ONE);
        gl.glBufferSubData(GL_ARRAY_BUFFER, 0,
                           static_cast<GLsizeiptr>(glowCount * sizeof(GLVertex)),
                           m_glowVertices.data());
        gl.glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(glowCount));
    }

    if (bodyCount > 0) {
        gl.glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl.glBufferSubData(GL_ARRAY_BUFFER,
                           static_cast<GLsizeiptr>(glowCount * sizeof(GLVertex)),
                           static_cast<GLsizeiptr>(bodyCount * sizeof(GLVertex)),
                           m_bodyVertices.data());
        gl.glDrawArrays(GL_TRIANGLES,
                        static_cast<GLint>(glowCount),
                        static_cast<GLsizei>(bodyCount));
    }

    gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
    gl.glBindVertexArray(0);
    shader.unbind(gl);
}

} // namespace beyco
