// SPDX-License-Identifier: MIT
#pragma once

#include "styles/IVisualizerStyle.h"

#include <array>

namespace beyco {

// Ported & optimized from AIMP StyleGL3: Aurora Neon Multi-Layer Additive Glow
// Fixes the original redundant per-bar draw calls -> only 2 batched draw calls per frame!
class StyleGL3 final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Aurora Neon"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl,
                const ShaderProgram& shader,
                const RenderFrame& frame) override;

private:
    static constexpr std::size_t kGlowVerticesPerBar = 18; // 3 glow quads * 6
    static constexpr std::size_t kBodyVerticesPerBar = 24; // border + body + cap + inner light
    static constexpr std::size_t kMaxGlowVertices = kMaxBars * kGlowVerticesPerBar;
    static constexpr std::size_t kMaxBodyVertices = kMaxBars * kBodyVerticesPerBar;
    static constexpr std::size_t kTotalMaxVertices = kMaxGlowVertices + kMaxBodyVertices;

    std::array<GLVertex, kMaxGlowVertices> m_glowVertices{};
    std::array<GLVertex, kMaxBodyVertices> m_bodyVertices{};
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    float m_time = 0.0f;
};

} // namespace beyco
