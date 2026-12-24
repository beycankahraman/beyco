// SPDX-License-Identifier: MIT
#pragma once

#include "styles/IVisualizerStyle.h"

#include <array>
#include <vector>

namespace beyco {

// Ported from GDI3: 4-zone Classic VU Meter (Green/Yellow/Orange/Red) + White Peak Hold
class StyleVuPeak final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Classic VU + Peak"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_verts;
    std::array<float, kMaxBars> m_smooth{};
    std::array<float, kMaxBars> m_peaks{};
    std::array<float, kMaxBars> m_peakHold{};
};

// Ported from GDI4 & 2D4: Vibrant 8-color Neon Prism with Left Bevel Highlight & Glow
class StyleNeonPrism final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Neon Prism"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smooth{};
};

// Ported from 2D1 / 2D3 / 2D5: Silky Liquid Glass Gradient Pillars + Glowing Cyan Peak Hold
class StyleGlassPeak final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Glass Pillars + Peak"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smooth{};
    std::array<float, kMaxBars> m_peaks{};
    std::array<float, kMaxBars> m_peakHold{};
};

// Ported from GDI6 & 2D6: 70/30 Aurora Mirror Floor Reflection
class StyleMirrorAurora final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Mirror Aurora 70/30"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smooth{};
};

} // namespace beyco
