// SPDX-License-Identifier: MIT
#pragma once

#include "styles/IVisualizerStyle.h"

#include <array>
#include <cstdint>
#include <vector>

namespace beyco {

// 21. 3D Wave Terrain — Scrolling 3D perspective wireframe audio mountain/ocean mesh + cyber rain
class StyleWaveTerrain3D final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("3D Wave Terrain"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    static constexpr int kRows = 24;
    static constexpr int kMaxCols = 42;
    struct RainDrop {
        float x = 0.0f;
        float y = 0.0f;
        float speed = 0.3f;
        float len = 0.05f;
    };

    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_core;
    std::array<float, kMaxBars> m_smooth{};
    std::array<std::array<float, kMaxCols>, kRows> m_history{};
    std::array<RainDrop, 56> m_rain{};
    float m_scrollAcc = 0.0f;
    float m_time = 0.0f;
};

// 22. 3D Rotating Bars — Classic Winamp-inspired 3D rotating extruded spectrum grid + stereo scopes
class StyleRotatingBars3D final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("3D Rotating Bars"); }
    bool needsStereo() const override { return true; }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    static constexpr int kDepth = 10;
    static constexpr int kMaxCols = 22;
    struct BarDrawItem {
        float depth = 0.0f;
        int col = 0;
        int row = 0;
        float height = 0.0f;
    };

    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_solid;
    std::vector<GLVertex> m_overlay;
    std::vector<BarDrawItem> m_order;
    std::array<float, kMaxBars> m_smooth{};
    std::array<float, kMaxBars> m_smoothL{};
    std::array<float, kMaxBars> m_smoothR{};
    std::array<std::array<float, kMaxCols>, kDepth> m_history{};
    float m_scrollAcc = 0.0f;
    float m_angle = 0.55f;
    float m_scopePhase = 0.0f;
};

// 23. 3D Radial Disc — Tilted 3D rainbow turntable disc with sharp vertical spectral spikes
class StyleRadialDisc3D final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("3D Radial Disc"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_core;
    std::array<float, kMaxBars> m_smooth{};
    std::array<float, kMaxBars> m_fast{};
    float m_time = 0.0f;
};

// 24. Spiral Vortex Mesh — 3D logarithmic wireframe spiral canyon pulsing from center outward
class StyleSpiralVortex3D final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Spiral Vortex Mesh"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    static constexpr int kTurns = 5;
    static constexpr int kSegsPerTurn = 48;
    static constexpr int kTotalPts = kTurns * kSegsPerTurn + 1;

    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_core;
    std::array<float, kMaxBars> m_smooth{};
    std::array<float, kTurns + 2> m_ringPulse{};
    float m_time = 0.0f;
};

// 25. Neon Tunnel Warp — Infinite 3D flying dual-color neon polygon wireframe tunnel + starbursts
class StyleNeonTunnel final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Neon Tunnel Warp"); }
    bool hasActiveParticles() const override { return m_activeFlashes > 0; }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    struct StarFlash {
        float angle = 0.0f;
        float z = 1.0f;
        float life = 0.0f;
        float hue = 0.0f;
        bool active = false;
    };

    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_core;
    std::array<float, kMaxBars> m_smooth{};
    std::array<StarFlash, 16> m_flashes{};
    int m_activeFlashes = 0;
    float m_zOffset = 0.0f;
    float m_twist = 0.0f;
    float m_prevBass = 0.0f;
    uint32_t m_rng = 0x51A7F00Du;
};

// 26. Hyperspace Lasers — 3D starfield warp streaks + crossed diagonal neon laser blades
class StyleHyperspaceLasers final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Hyperspace Lasers"); }
    bool hasActiveParticles() const override { return m_energy > 0.01f; }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    struct WarpStreak {
        float x = 0.0f;
        float y = 0.0f;
        float z = 1.0f;
        float prevZ = 1.0f;
        float hue = 0.5f;
        float speed = 1.0f;
        int band = 0;
    };

    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_core;
    std::array<float, kMaxBars> m_smooth{};
    std::array<WarpStreak, 150> m_streaks{};
    float m_time = 0.0f;
    float m_energy = 0.0f;
    uint32_t m_rng = 0x9E3779B9u;
};

// 27. Cyber Core Cylinder — Tilted 3D holographic rotating energy cylinder + cyber circuit grid
class StyleCyberCylinder3D final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Cyber Core Cylinder"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_core;
    std::array<float, kMaxBars> m_smooth{};
    float m_spin = 0.0f;
    float m_time = 0.0f;
};

// 28. Winamp Scope Ribbons — True stereo multi-layer glowing oscilloscope waves with echo trails
class StyleWinampRibbons final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Winamp Scope Ribbons"); }
    bool needsStereo() const override { return true; }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    static constexpr int kRibbons = 6;
    static constexpr int kPts = 56;
    static constexpr int kTrails = 4;

    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_core;
    std::array<float, kMaxBars> m_smoothL{};
    std::array<float, kMaxBars> m_smoothR{};
    std::array<std::array<std::array<float, kPts>, kRibbons>, kTrails> m_trailY{};
    int m_trailHead = 0;
    float m_trailAcc = 0.0f;
    float m_time = 0.0f;
};

} // namespace beyco
