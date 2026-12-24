// SPDX-License-Identifier: MIT
#pragma once

#include "styles/IVisualizerStyle.h"

#include <array>

namespace beyco {

// Ported from AIMP StyleGL2: Aurora Palette Gradient Bars with Ambient Glow & Pulse
class StyleGL2 final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Aurora"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl,
                const ShaderProgram& shader,
                const RenderFrame& frame) override;

private:
    static constexpr std::size_t kVerticesPerBar = 24;
    static constexpr std::size_t kMaxVertices = kMaxBars * kVerticesPerBar;

    std::array<GLVertex, kMaxVertices> m_vertices{};
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    float m_time = 0.0f;
};

} // namespace beyco
