// SPDX-License-Identifier: MIT
#pragma once

#include "styles/IVisualizerStyle.h"

#include <array>
#include <cstdint>
#include <vector>

namespace beyco {

// 15. Rotating Circular Electric Lightning Ring with Branching Bolts
class StyleLightningRing final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Yıldırım Çemberi"); }
    bool hasActiveParticles() const override { return m_activeBolts > 0; }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    struct Bolt {
        float angle = 0.0f;
        float length = 0.0f;
        float life = 0.0f;
        float maxLife = 0.25f;
        uint32_t seed = 1;
        float r = 0.3f, g = 0.85f, b = 1.0f;
        bool active = false;
    };

    static constexpr std::size_t kMaxBolts = 28;
    float rand01(uint32_t& state) const noexcept;
    void emitBranch(float x0, float y0, float angle, float len, float width,
                    int segs, float alpha, float r, float g, float b,
                    uint32_t& rng, int depth);

    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_core;
    std::array<float, kMaxBars> m_smooth{};
    std::array<Bolt, kMaxBolts> m_bolts{};
    int m_activeBolts = 0;
    float m_rotation = 0.0f;
    uint32_t m_rng = 0x9E3779B9u;
};

// 16. Minimalist Circular Spectrum Ring (inspired by 1.webp)
class StyleCircularSpectrum final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Dairesel Spektrum"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smooth{};
    float m_rotation = 0.0f;
};

// 17. Radial Dotted Sound Wave Ring (inspired by circular dotted equalizer)
class StyleRadialDots final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Dairesel Noktalı Dalga"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    static constexpr int kMaxSpokes = 100;
    static constexpr int kDotsPerSpoke = 18;
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_verts;
    std::array<float, kMaxBars> m_smooth{};
    float m_rotation = 0.0f;
};

// 18. Kick Pump Core + Outer Capsule Ring + Starfield + Wave Ribbon (inspired by kick-pump.jpg)
class StyleKickPump final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Bas Nabzı & Yıldızlar"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    struct Star {
        float angle = 0.0f;
        float dist = 0.2f; // normalized 0..1.4
        float speed = 0.08f;
        float size = 1.5f;
    };
    static constexpr std::size_t kStarCount = 72;

    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smooth{};
    std::array<Star, kStarCount> m_stars{};
    float m_time = 0.0f;
    float m_bassSmooth = 0.0f;
};

// 19. Expanding Audio Shockwave Ripples (inspired by Prewiev Kick&Bass.jpg)
class StyleShockwaveRings final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Şok Dalgaları"); }
    bool hasActiveParticles() const override { return m_activeRings > 0; }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    struct RingWave {
        float radius = 0.0f;   // 0..1.3 normalized to half-diagonal
        float energy = 0.0f;
        float phase = 0.0f;
        float wobbleFreq = 6.0f;
        bool active = false;
    };
    static constexpr std::size_t kMaxRings = 10;

    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smooth{};
    std::array<RingWave, kMaxRings> m_rings{};
    int m_activeRings = 0;
    float m_prevBass = 0.0f;
    float m_spawnCooldown = 0.0f;
    float m_time = 0.0f;
};

// 20. Spectral Frequency Mandala (inspired by spectral mandala webp)
class StyleSpectralMandala final : public IVisualizerStyle {
public:
    QString displayName() const override { return QStringLiteral("Spektral Mandala"); }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

private:
    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smooth{};
    float m_time = 0.0f;
};

} // namespace beyco
