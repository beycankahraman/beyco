// SPDX-License-Identifier: MIT
#include "styles/StyleSparks.h"

#include <algorithm>
#include <cmath>

namespace beyco {

float StyleSparksBase::nextRand01() noexcept {
    // Fast xorshift32 (zero syscall, deterministic-cost RT safe)
    uint32_t x = m_rngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m_rngState = x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

bool StyleSparksBase::initialize(QOpenGLFunctions_3_3_Core& gl) {
    const std::size_t maxV = kMaxBars * 18 + kMaxParticles * 18 + 12;
    m_glow.reserve(maxV);
    m_body.reserve(maxV);
    m_smooth.fill(0.0f);
    for (auto& p : m_particles) p.active = false;
    m_activeCount = 0;
    return m_mesh.init(gl, maxV);
}

void StyleSparksBase::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleSparksBase::spawnParticle(float x, float y, float intensity, float screenH) {
    for (auto& p : m_particles) {
        if (p.active) continue;
        const float scale = std::max(0.5f, screenH / 720.0f);
        const float rx = nextRand01() * 2.0f - 1.0f;
        const float ry = nextRand01();

        p.x = x;
        p.y = y;
        p.vx = rx * 110.0f * scale;
        p.vy = -(160.0f + ry * 240.0f) * scale * (0.65f + intensity * 0.65f);
        p.life = 0.85f + nextRand01() * 0.45f;
        p.maxLife = p.life;
        p.size = (2.0f + nextRand01() * 2.8f) * scale;
        p.active = true;
        ++m_activeCount;
        break;
    }
}

void StyleSparksBase::updateParticles(float dt, float screenW, float screenH) {
    const float scale = std::max(0.5f, screenH / 720.0f);
    const float gravity = 520.0f * scale;
    const float drag = std::pow(0.992f, dt * 60.0f);

    m_activeCount = 0;
    for (auto& p : m_particles) {
        if (!p.active) continue;
        p.life -= dt;
        if (p.life <= 0.0f) {
            p.active = false;
            continue;
        }
        p.vy += gravity * dt;
        p.vx *= drag;
        p.x += p.vx * dt;
        p.y += p.vy * dt;

        if (p.y > screenH + 10.0f || p.x < -10.0f || p.x > screenW + 10.0f) {
            p.active = false;
            continue;
        }
        ++m_activeCount;
    }
}

void StyleSparksBase::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    const float bgA = std::clamp(frame.bgOpacity, 0.20f, 1.0f);
    gl.glClearColor(0.0f, 0.0f, 0.0f, bgA);
    gl.glClear(GL_COLOR_BUFFER_BIT);

    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.54f, 0.14f);
    updateParticles(frame.dtSeconds, frame.width, frame.height);

    const SparkTheme th = theme();
    const float gap = std::max(2.5f, std::min(6.0f, frame.width / (count * 8.0f)));
    const float barW = (frame.width - gap * (count + 1)) / static_cast<float>(count);
    if (barW <= 0.5f) return;

    const float baseline = frame.height - 5.0f;
    const float maxH = frame.height * 0.84f;

    m_glow.clear();
    m_body.clear();

    // Subtle bottom ambient haze (from Style2D7/2D8)
    pushQuadV(m_glow, 0.0f, frame.height * 0.62f, frame.width, frame.height,
              th.bgGlow[0], th.bgGlow[1], th.bgGlow[2], 0.0f,
              th.bgGlow[0], th.bgGlow[1], th.bgGlow[2], th.bgGlow[3]);

    // Spectrum bars + spark emission
    for (int i = 0; i < count; ++i) {
        const float lvl = m_smooth[i];
        const float barH = std::max(2.5f, lvl * maxH);
        const float x = gap + static_cast<float>(i) * (barW + gap);
        const float top = baseline - barH;
        const float mid = baseline - barH * 0.52f;

        // Upper half gradient (top -> mid)
        pushQuadV(m_body, x, top, x + barW, mid,
                  th.barTop[0], th.barTop[1], th.barTop[2], 0.98f,
                  th.barMid[0], th.barMid[1], th.barMid[2], 0.96f);

        // Lower half gradient (mid -> bottom)
        pushQuadV(m_body, x, mid, x + barW, baseline,
                  th.barMid[0], th.barMid[1], th.barMid[2], 0.96f,
                  th.barBot[0], th.barBot[1], th.barBot[2], 0.95f);

        // Emit sparks on active peaks
        if (lvl > 0.28f && nextRand01() < lvl * 0.45f) {
            const float sx = x + barW * (0.25f + 0.5f * nextRand01());
            spawnParticle(sx, top, lvl, frame.height);
        }
    }

    // Batched spark halos + trails + bright cores
    for (const auto& p : m_particles) {
        if (!p.active) continue;
        const float a = std::clamp(p.life / p.maxLife, 0.0f, 1.0f);

        // Additive glow halo
        const float haloR = p.size * 2.8f;
        pushQuadV(m_glow, p.x - haloR, p.y - haloR, p.x + haloR, p.y + haloR,
                  th.sparkGlow[0], th.sparkGlow[1], th.sparkGlow[2], a * 0.28f,
                  th.sparkGlow[0], th.sparkGlow[1], th.sparkGlow[2], a * 0.14f);

        // Trail streak (oriented along velocity)
        const float tailX = p.x - p.vx * 0.030f;
        const float tailY = p.y - p.vy * 0.030f;
        const float dx = p.x - tailX;
        const float dy = p.y - tailY;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len > 0.5f) {
            const float nx = (-dy / len) * (p.size * 0.55f);
            const float ny = (dx / len) * (p.size * 0.55f);
            const GLVertex v0{p.x + nx, p.y + ny, th.trail[0], th.trail[1], th.trail[2], a * 0.65f};
            const GLVertex v1{p.x - nx, p.y - ny, th.trail[0], th.trail[1], th.trail[2], a * 0.65f};
            const GLVertex v2{tailX - nx * 0.3f, tailY - ny * 0.3f, th.trail[0], th.trail[1], th.trail[2], 0.0f};
            const GLVertex v3{tailX + nx * 0.3f, tailY + ny * 0.3f, th.trail[0], th.trail[1], th.trail[2], 0.0f};
            m_glow.push_back(v0); m_glow.push_back(v1); m_glow.push_back(v2);
            m_glow.push_back(v0); m_glow.push_back(v2); m_glow.push_back(v3);
        }

        // Bright core
        const float r = p.size * 0.85f;
        pushQuadV(m_body, p.x - r, p.y - r, p.x + r, p.y + r,
                  th.sparkCore[0], th.sparkCore[1], th.sparkCore[2], a,
                  th.sparkGlow[0], th.sparkGlow[1], th.sparkGlow[2], a * 0.9f);
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

StyleSparksBase::SparkTheme StyleIceSparks::theme() const {
    return {
        {0.42f, 0.96f, 1.00f},       // barTop: ice cyan
        {0.06f, 0.62f, 1.00f},       // barMid: electric blue
        {0.04f, 0.20f, 0.72f},       // barBot: deep ocean blue
        {0.04f, 0.32f, 0.65f, 0.18f},// bgGlow
        {1.00f, 0.95f, 0.72f},       // sparkCore: warm gold
        {1.00f, 0.65f, 0.12f},       // sparkGlow: amber
        {1.00f, 0.52f, 0.08f},       // trail
    };
}

StyleSparksBase::SparkTheme StyleVolcanoSparks::theme() const {
    return {
        {1.00f, 0.95f, 0.48f},       // barTop: incandescent yellow
        {1.00f, 0.42f, 0.04f},       // barMid: molten orange
        {0.48f, 0.04f, 0.01f},       // barBot: deep lava crimson
        {1.00f, 0.20f, 0.02f, 0.18f},// bgGlow
        {1.00f, 0.95f, 0.65f},       // sparkCore
        {1.00f, 0.38f, 0.02f},       // sparkGlow
        {1.00f, 0.22f, 0.01f},       // trail
    };
}

} // namespace beyco
