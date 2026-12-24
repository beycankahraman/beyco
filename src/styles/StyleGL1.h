// SPDX-License-Identifier: MIT
#pragma once

#include "styles/IVisualizerStyle.h"

#include <array>

namespace beyco {

// Ported from AIMP StyleGL1: Warm Fire / Amber Gradient Bars
class StyleGL1 final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Ateş (Fire)"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl,
                const ShaderProgram& shader,
                const RenderFrame& frame) override;

private:
    static constexpr std::size_t kMaxVertices = kMaxBars * 6;
    std::array<GLVertex, kMaxVertices> m_vertices{};
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
};

} // namespace beyco
