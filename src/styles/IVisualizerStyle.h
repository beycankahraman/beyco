// SPDX-License-Identifier: MIT
#pragma once

#include "render/ShaderProgram.h"

#include <QOpenGLFunctions_3_3_Core>
#include <QString>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace beyco {

struct RenderFrame {
    float width = 1.0f;
    float height = 1.0f;
    float bgOpacity = 0.80f;      // 0.20 .. 1.00
    float dtSeconds = 1.0f / 60.0f;
    int barCount = 20;            // 8 .. 50
    const float* levels = nullptr;       // Default smoothed mono [0..1]
    const float* targets = nullptr;      // Instant adaptive mono targets [0..1] for per-style smoothing
    const float* leftLevels = nullptr;   // True stereo Left channel [0..1]
    const float* rightLevels = nullptr;  // True stereo Right channel [0..1]
    const float* leftTargets = nullptr;  // Instant Left targets [0..1]
    const float* rightTargets = nullptr; // Instant Right targets [0..1]
};

class IVisualizerStyle {
public:
    static constexpr int kMaxBars = 50;

    virtual ~IVisualizerStyle() = default;

    virtual QString displayName() const = 0;
    virtual bool needsStereo() const { return false; }
    virtual bool hasActiveParticles() const { return false; }
    virtual bool initialize(QOpenGLFunctions_3_3_Core& gl) = 0;
    virtual void release(QOpenGLFunctions_3_3_Core& gl) = 0;
    virtual void render(QOpenGLFunctions_3_3_Core& gl,
                        const ShaderProgram& shader,
                        const RenderFrame& frame) = 0;
};

// Vertical gradient quad (top color r1/g1/b1/a1 -> bottom color r2/g2/b2/a2) into fixed array
template <std::size_t N>
inline void appendQuad(std::array<GLVertex, N>& buffer,
                       std::size_t& count,
                       float x1, float y1,
                       float x2, float y2,
                       float r1, float g1, float b1,
                       float r2, float g2, float b2,
                       float alpha = 1.0f) noexcept {
    if (count + 6 > N) return;
    const GLVertex a{x1, y1, r1, g1, b1, alpha};
    const GLVertex b{x2, y1, r1, g1, b1, alpha};
    const GLVertex c{x2, y2, r2, g2, b2, alpha};
    const GLVertex d{x1, y2, r2, g2, b2, alpha};
    buffer[count++] = a;
    buffer[count++] = b;
    buffer[count++] = c;
    buffer[count++] = a;
    buffer[count++] = c;
    buffer[count++] = d;
}

// Vertical gradient quad with independent top/bottom alpha into pre-reserved vector
inline void pushQuadV(std::vector<GLVertex>& out,
                      float x1, float y1, float x2, float y2,
                      float r1, float g1, float b1, float a1,
                      float r2, float g2, float b2, float a2) {
    out.push_back({x1, y1, r1, g1, b1, a1});
    out.push_back({x2, y1, r1, g1, b1, a1});
    out.push_back({x2, y2, r2, g2, b2, a2});
    out.push_back({x1, y1, r1, g1, b1, a1});
    out.push_back({x2, y2, r2, g2, b2, a2});
    out.push_back({x1, y2, r2, g2, b2, a2});
}

// Horizontal gradient quad (left color -> right color) into pre-reserved vector
inline void pushQuadH(std::vector<GLVertex>& out,
                      float x1, float y1, float x2, float y2,
                      float rL, float gL, float bL, float aL,
                      float rR, float gR, float bR, float aR) {
    out.push_back({x1, y1, rL, gL, bL, aL});
    out.push_back({x2, y1, rR, gR, bR, aR});
    out.push_back({x2, y2, rR, gR, bR, aR});
    out.push_back({x1, y1, rL, gL, bL, aL});
    out.push_back({x2, y2, rR, gR, bR, aR});
    out.push_back({x1, y2, rL, gL, bL, aL});
}

// Arbitrary-angle thick beam / lightning / ring segment (2 triangles = 6 vertices)
inline void pushSegment(std::vector<GLVertex>& out,
                        float x1, float y1, float x2, float y2,
                        float halfW,
                        float r1, float g1, float b1, float a1,
                        float r2, float g2, float b2, float a2) {
    const float dx = x2 - x1;
    const float dy = y2 - y1;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f) return;
    const float nx = (-dy / len) * halfW;
    const float ny = (dx / len) * halfW;
    const GLVertex v0{x1 + nx, y1 + ny, r1, g1, b1, a1};
    const GLVertex v1{x1 - nx, y1 - ny, r1, g1, b1, a1};
    const GLVertex v2{x2 - nx, y2 - ny, r2, g2, b2, a2};
    const GLVertex v3{x2 + nx, y2 + ny, r2, g2, b2, a2};
    out.push_back(v0); out.push_back(v1); out.push_back(v2);
    out.push_back(v0); out.push_back(v2); out.push_back(v3);
}

// Radial oriented bar / dot from inner distance rInner to outer distance rOuter along (cosA, sinA)
inline void pushRadialBar(std::vector<GLVertex>& out,
                          float cx, float cy,
                          float cosA, float sinA,
                          float rInner, float rOuter,
                          float halfW,
                          float r1, float g1, float b1, float a1,
                          float r2, float g2, float b2, float a2) {
    const float x1 = cx + cosA * rInner;
    const float y1 = cy + sinA * rInner;
    const float x2 = cx + cosA * rOuter;
    const float y2 = cy + sinA * rOuter;
    const float nx = -sinA * halfW;
    const float ny = cosA * halfW;
    const GLVertex v0{x1 + nx, y1 + ny, r1, g1, b1, a1};
    const GLVertex v1{x1 - nx, y1 - ny, r1, g1, b1, a1};
    const GLVertex v2{x2 - nx, y2 - ny, r2, g2, b2, a2};
    const GLVertex v3{x2 + nx, y2 + ny, r2, g2, b2, a2};
    out.push_back(v0); out.push_back(v1); out.push_back(v2);
    out.push_back(v0); out.push_back(v2); out.push_back(v3);
}

// Helper for per-style custom attack/release smoothing
inline void smoothLevels(const float* targets,
                         std::array<float, IVisualizerStyle::kMaxBars>& state,
                         int count,
                         float dtSeconds,
                         float attack60,
                         float release60) noexcept {
    if (!targets) return;
    const float fpsScale = std::clamp(dtSeconds * 60.0f, 0.25f, 3.0f);
    const float a = 1.0f - std::pow(1.0f - attack60, fpsScale);
    const float r = 1.0f - std::pow(1.0f - release60, fpsScale);
    for (int i = 0; i < count; ++i) {
        const float t = std::clamp(targets[i], 0.0f, 1.0f);
        const float k = (t > state[i]) ? a : r;
        state[i] += (t - state[i]) * k;
        if (state[i] < 0.001f) state[i] = 0.0f;
    }
}

// Reusable dynamic VAO/VBO helper for styles (pre-allocated once, zero per-frame allocations)
struct DynamicQuadMesh {
    GLuint vao = 0;
    GLuint vbo = 0;
    std::size_t capacityVertices = 0;

    bool init(QOpenGLFunctions_3_3_Core& gl, std::size_t maxVertices) {
        release(gl);
        capacityVertices = maxVertices;
        gl.glGenVertexArrays(1, &vao);
        gl.glGenBuffers(1, &vbo);
        if (!vao || !vbo) {
            release(gl);
            return false;
        }
        gl.glBindVertexArray(vao);
        gl.glBindBuffer(GL_ARRAY_BUFFER, vbo);
        gl.glBufferData(GL_ARRAY_BUFFER,
                        static_cast<GLsizeiptr>(maxVertices * sizeof(GLVertex)),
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

    void release(QOpenGLFunctions_3_3_Core& gl) {
        if (vbo) { gl.glDeleteBuffers(1, &vbo); vbo = 0; }
        if (vao) { gl.glDeleteVertexArrays(1, &vao); vao = 0; }
        capacityVertices = 0;
    }

    void draw(QOpenGLFunctions_3_3_Core& gl, const std::vector<GLVertex>& verts, bool additive = false) const {
        if (!vao || !vbo || verts.empty()) return;
        const std::size_t n = std::min(verts.size(), capacityVertices);
        gl.glEnable(GL_BLEND);
        if (additive) {
            gl.glBlendFunc(GL_ONE, GL_ONE);
        } else {
            gl.glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        }
        gl.glBindVertexArray(vao);
        gl.glBindBuffer(GL_ARRAY_BUFFER, vbo);
        gl.glBufferSubData(GL_ARRAY_BUFFER, 0,
                           static_cast<GLsizeiptr>(n * sizeof(GLVertex)),
                           verts.data());
        gl.glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(n));
        gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
        gl.glBindVertexArray(0);
    }
};

} // namespace beyco
