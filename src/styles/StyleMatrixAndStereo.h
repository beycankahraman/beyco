// SPDX-License-Identifier: MIT
#pragma once

#include "styles/IVisualizerStyle.h"

#include <array>
#include <vector>

namespace beyco {

// 10. Row-Column LED Block Matrix + Floating Peak Brick
class StyleLedMatrix final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("LED Matrix"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    static constexpr int kRows = 28;
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_verts;
    std::array<float, kMaxBars> m_smooth{};
    std::array<float, kMaxBars> m_peaks{};
    std::array<float, kMaxBars> m_peakHold{};
};

// 11. 65/35 Mirror LED Block Matrix (horizon line at 35% from bottom + fading LED reflection)
class StyleLedMirror final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Mirror LED Matrix"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    static constexpr int kMainRows = 22;
    static constexpr int kReflRows = 10;
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_verts;
    std::array<float, kMaxBars> m_smooth{};
};

// 12. Horizontal Center-Mirrored Wave (bars expand left & right from glowing center vertical axis)
class StyleHorizontalMirror final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Horizontal Mirror Wave"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smooth{};
};

// 13. TRUE STEREO Horizontal Facing Bars (Left channel from left edge -> center, Right channel from right edge -> center)
// Bass faces bass at bottom, treble faces treble at top!
class StyleStereoHorizontal final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Stereo Horizontal (L ⇄ R)"); }
    bool needsStereo() const override { return true; }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smoothL{};
    std::array<float, kMaxBars> m_smoothR{};
};

// 14. TRUE STEREO Dual-Wing + 65/35 Mirror Reflection
// Left wing = Left channel (bass near center -> treble left), Right wing = Right channel (bass near center -> treble right)
// Both cast a fading mirror reflection below the 35% horizon line!
class StyleStereoMirror final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Stereo Dual-Wing + Mirror"); }
    bool needsStereo() const override { return true; }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smoothL{};
    std::array<float, kMaxBars> m_smoothR{};
};

} // namespace beyco
