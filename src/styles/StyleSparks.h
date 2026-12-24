// SPDX-License-Identifier: MIT
#pragma once

#include "styles/IVisualizerStyle.h"

#include <array>
#include <cstdint>
#include <vector>

namespace beyco {

// Shared base for particle-emitting bar styles (ported from Direct2D Style2D7 & Style2D8)
class StyleSparksBase : public IVisualizerStyle {
public:
    bool hasActiveParticles() const override { return m_activeCount > 0; }
    bool initialize(QOpenGLFunctions_3_3_Core& gl) override;
    void release(QOpenGLFunctions_3_3_Core& gl) override;
    void render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) override;

protected:
    struct SparkTheme {
        float barTop[3];
        float barMid[3];
        float barBot[3];
        float bgGlow[4];
        float sparkCore[3];
        float sparkGlow[3];
        float trail[3];
    };

    virtual SparkTheme theme() const = 0;

private:
    struct Particle {
        float x = 0.0f;
        float y = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float life = 0.0f;
        float maxLife = 1.0f;
        float size = 2.0f;
        bool active = false;
    };

    static constexpr std::size_t kMaxParticles = 180;

    float nextRand01() noexcept;
    void spawnParticle(float x, float y, float intensity, float screenH);
    void updateParticles(float dt, float screenW, float screenH);

    DynamicQuadMesh m_mesh;
    std::vector<GLVertex> m_glow;
    std::vector<GLVertex> m_body;
    std::array<float, kMaxBars> m_smooth{};
    std::array<Particle, kMaxParticles> m_particles{};
    int m_activeCount = 0;
    uint32_t m_rngState = 0x5A3C9E1Du;
};

// Ported from Style2D7: Ice Blue Bars with Golden Flying Sparks
class StyleIceSparks final : public StyleSparksBase {
public:
    QString displayName() const override { return QStringLiteral("Buz Kıvılcımları"); }
protected:
    SparkTheme theme() const override;
};

// Ported from Style2D8: Volcanic Lava Flame Bars with Fire Embers
class StyleVolcanoSparks final : public StyleSparksBase {
public:
    QString displayName() const override { return QStringLiteral("Volkan Kıvılcımları"); }
protected:
    SparkTheme theme() const override;
};

} // namespace beyco
