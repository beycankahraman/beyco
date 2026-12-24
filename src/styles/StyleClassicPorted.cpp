// SPDX-License-Identifier: MIT
#include "styles/StyleClassicPorted.h"

#include <algorithm>
#include <cmath>

namespace beyco {

namespace {
constexpr float kNeon8[8][3] = {
    {0.00f, 0.96f, 0.52f},
    {0.00f, 0.92f, 0.80f},
    {0.00f, 0.74f, 1.00f},
    {0.22f, 0.46f, 1.00f},
    {0.56f, 0.30f, 1.00f},
    {0.88f, 0.25f, 0.92f},
    {1.00f, 0.28f, 0.58f},
    {1.00f, 0.46f, 0.24f},
};

void clearBlackBg(QOpenGLFunctions_3_3_Core& gl, float opacity) {
    const float bgA = std::clamp(opacity, 0.20f, 1.0f);
    gl.glClearColor(0.0f, 0.0f, 0.0f, bgA);
    gl.glClear(GL_COLOR_BUFFER_BIT);
}
} // namespace

// ============================================================
// StyleVuPeak (GDI3)
// ============================================================

bool StyleVuPeak::initialize(QOpenGLFunctions_3_3_Core& gl) {
    m_verts.reserve(kMaxBars * 36);
    m_smooth.fill(0.0f);
    m_peaks.fill(0.0f);
    m_peakHold.fill(0.0f);
    return m_mesh.init(gl, kMaxBars * 36);
}

void StyleVuPeak::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleVuPeak::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.78f, 0.16f);

    const float gap = std::max(2.0f, std::min(6.0f, frame.width / (count * 7.0f)));
    const float barW = (frame.width - gap * (count + 1)) / static_cast<float>(count);
    if (barW <= 0.5f) return;

    constexpr float kZoneColors[4][3] = {
        {0.14f, 0.78f, 0.26f}, // Green
        {0.94f, 0.86f, 0.14f}, // Yellow
        {1.00f, 0.55f, 0.10f}, // Orange
        {0.95f, 0.18f, 0.18f}, // Red
    };
    constexpr float kBounds[5] = {0.0f, 0.35f, 0.60f, 0.80f, 1.0f};

    const float maxH = frame.height * 0.94f;
    const float baseline = frame.height - 4.0f;
    const float peakH = std::max(3.0f, frame.height * 0.005f);

    m_verts.clear();
    for (int i = 0; i < count; ++i) {
        const float lvl = m_smooth[i];
        if (lvl > m_peaks[i]) {
            m_peaks[i] = lvl;
            m_peakHold[i] = 0.32f; // hold ~320 ms
        } else if (m_peakHold[i] > 0.0f) {
            m_peakHold[i] -= frame.dtSeconds;
        } else {
            m_peaks[i] = std::max(0.0f, m_peaks[i] - frame.dtSeconds * 0.75f);
        }

        const float x = gap + static_cast<float>(i) * (barW + gap);
        const float barH = lvl * maxH;
        const float barTop = baseline - barH;

        for (int z = 0; z < 4; ++z) {
            const float zBot = baseline - maxH * kBounds[z];
            const float zTop = baseline - maxH * kBounds[z + 1];
            const float dTop = std::max(barTop, zTop);
            const float dBot = std::min(baseline, zBot);
            if (dBot <= dTop) continue;
            const float* c = kZoneColors[z];
            pushQuadV(m_verts, x, dTop, x + barW, dBot,
                      c[0], c[1], c[2], 0.96f,
                      c[0] * 0.82f, c[1] * 0.82f, c[2] * 0.82f, 0.96f);
        }

        if (m_peaks[i] > 0.005f) {
            const float py = baseline - m_peaks[i] * maxH;
            pushQuadV(m_verts, x, py - peakH, x + barW, py,
                      0.96f, 0.98f, 1.0f, 0.98f,
                      0.82f, 0.86f, 0.92f, 0.98f);
        }
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_verts, false);
    shader.unbind(gl);
}

// ============================================================
// StyleNeonPrism (GDI4 / 2D4)
// ============================================================

bool StyleNeonPrism::initialize(QOpenGLFunctions_3_3_Core& gl) {
    m_glow.reserve(kMaxBars * 6);
    m_body.reserve(kMaxBars * 24);
    m_smooth.fill(0.0f);
    return m_mesh.init(gl, kMaxBars * 24);
}

void StyleNeonPrism::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleNeonPrism::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.62f, 0.14f);

    const float gap = std::max(2.0f, std::min(5.0f, frame.width / (count * 8.0f)));
    const float barW = (frame.width - gap * (count + 1)) / static_cast<float>(count);
    if (barW <= 0.5f) return;

    const float baseline = frame.height - 4.0f;
    const float maxH = frame.height * 0.91f;

    m_glow.clear();
    m_body.clear();
    for (int i = 0; i < count; ++i) {
        const float lvl = m_smooth[i];
        const float barH = std::max(3.0f, lvl * maxH);
        const float x = gap + static_cast<float>(i) * (barW + gap);
        const float top = baseline - barH;
        const float* c = kNeon8[std::min(7, (i * 8) / count)];

        // Soft outer glow
        pushQuadV(m_glow, x - 3.0f, top - 3.0f, x + barW + 3.0f, baseline + 2.0f,
                  c[0], c[1], c[2], 0.18f,
                  c[0] * 0.4f, c[1] * 0.4f, c[2] * 0.4f, 0.04f);

        // Main neon gradient body (bright top -> deep saturated base)
        pushQuadV(m_body, x, top, x + barW, baseline,
                  std::min(1.0f, c[0] + 0.25f), std::min(1.0f, c[1] + 0.25f), std::min(1.0f, c[2] + 0.25f), 0.98f,
                  c[0] * 0.48f, c[1] * 0.48f, c[2] * 0.48f, 0.94f);

        // Bright left prism highlight bevel (from GDI4/2D4)
        const float bevelW = std::max(1.5f, barW * 0.22f);
        if (barW >= 4.0f && barH >= 6.0f) {
            pushQuadV(m_body, x + 1.0f, top + 2.0f, x + 1.0f + bevelW, baseline - 2.0f,
                      1.0f, 1.0f, 1.0f, 0.34f,
                      1.0f, 1.0f, 1.0f, 0.08f);
        }

        // Crisp white top edge
        pushQuadV(m_body, x, top, x + barW, std::min(baseline, top + 2.5f),
                  1.0f, 1.0f, 1.0f, 0.98f,
                  c[0], c[1], c[2], 0.85f);
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

// ============================================================
// StyleGlassPeak (2D1 / 2D3 / 2D5)
// ============================================================

bool StyleGlassPeak::initialize(QOpenGLFunctions_3_3_Core& gl) {
    m_glow.reserve(kMaxBars * 12);
    m_body.reserve(kMaxBars * 48 + 6);
    m_smooth.fill(0.0f);
    m_peaks.fill(0.0f);
    m_peakHold.fill(0.0f);
    return m_mesh.init(gl, kMaxBars * 48 + 6);
}

void StyleGlassPeak::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleGlassPeak::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    // Silky liquid smoothing (distinct from fast VU!)
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.42f, 0.10f);

    const float gap = std::max(2.5f, std::min(6.0f, frame.width / (count * 7.5f)));
    const float barW = (frame.width - gap * (count + 1)) / static_cast<float>(count);
    if (barW <= 0.5f) return;

    // 5-stop vertical palette from Style2D1/Style2D3
    constexpr float kStops[5][3] = {
        {0.05f, 0.95f, 0.75f}, // bottom mint
        {0.05f, 0.65f, 1.00f}, // sky blue
        {0.40f, 0.35f, 1.00f}, // indigo
        {0.85f, 0.20f, 0.85f}, // magenta
        {1.00f, 0.35f, 0.25f}, // coral top
    };

    const float baseline = frame.height - 8.0f;
    const float maxH = frame.height * 0.86f;

    m_glow.clear();
    m_body.clear();

    // Subtle ambient floor line (from Style2D5)
    pushQuadV(m_body, gap, baseline + 2.0f, frame.width - gap, baseline + 4.0f,
              0.20f, 0.60f, 0.85f, 0.42f,
              0.20f, 0.60f, 0.85f, 0.42f);

    for (int i = 0; i < count; ++i) {
        const float lvl = m_smooth[i];
        if (lvl > m_peaks[i]) {
            m_peaks[i] = lvl;
            m_peakHold[i] = 0.25f;
        } else if (m_peakHold[i] > 0.0f) {
            m_peakHold[i] -= frame.dtSeconds;
        } else {
            m_peaks[i] = std::max(0.0f, m_peaks[i] - frame.dtSeconds * 0.85f);
        }

        const float x = gap + static_cast<float>(i) * (barW + gap);
        const float barH = std::max(2.0f, lvl * maxH);
        const float top = baseline - barH;

        // 4 vertical gradient segments so full 5-stop gradient scales smoothly along each bar
        for (int s = 0; s < 4; ++s) {
            const float f0 = s * 0.25f;
            const float f1 = (s + 1) * 0.25f;
            const float segBot = baseline - barH * f0;
            const float segTop = baseline - barH * f1;
            const float* cBot = kStops[s];
            const float* cTop = kStops[s + 1];
            pushQuadV(m_body, x, segTop, x + barW, segBot,
                      cTop[0], cTop[1], cTop[2], 0.94f,
                      cBot[0], cBot[1], cBot[2], 0.94f);
        }

        // Translucent inner glass sheen (from Style2D5)
        if (barW >= 6.0f && barH > 10.0f) {
            pushQuadV(m_body, x + 2.0f, top + 3.0f, x + barW - 2.0f, baseline - 3.0f,
                      1.0f, 1.0f, 1.0f, 0.14f,
                      1.0f, 1.0f, 1.0f, 0.04f);
        }

        // Glowing cyan Peak Hold bar (from Style2D3)
        if (m_peaks[i] > 0.01f) {
            const float py = baseline - m_peaks[i] * maxH;
            pushQuadV(m_glow, x - 2.0f, py - 5.0f, x + barW + 2.0f, py + 5.0f,
                      0.20f, 0.85f, 1.00f, 0.28f,
                      0.20f, 0.85f, 1.00f, 0.28f);
            pushQuadV(m_body, x, py - 2.0f, x + barW, py + 2.0f,
                      0.78f, 0.98f, 1.00f, 1.00f,
                      0.45f, 0.90f, 1.00f, 1.00f);
        }
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

// ============================================================
// StyleMirrorAurora (GDI6 & 2D6: 70/30 Mirror Floor Reflection)
// ============================================================

bool StyleMirrorAurora::initialize(QOpenGLFunctions_3_3_Core& gl) {
    m_glow.reserve(kMaxBars * 6 + 6);
    m_body.reserve(kMaxBars * 24 + 6);
    m_smooth.fill(0.0f);
    return m_mesh.init(gl, kMaxBars * 24 + 6);
}

void StyleMirrorAurora::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleMirrorAurora::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.50f, 0.12f);

    const float gap = std::max(2.0f, std::min(5.0f, frame.width / (count * 8.0f)));
    const float barW = (frame.width - gap * (count + 1)) / static_cast<float>(count);
    if (barW <= 0.5f) return;

    // Mirror horizon sits 32% up from the bottom (68% main above, 32% mirror reflection below)
    const float horizonY = frame.height * 0.68f;
    const float maxMainH = horizonY * 0.92f;
    const float maxReflH = (frame.height - horizonY) * 0.92f;

    m_glow.clear();
    m_body.clear();

    // Glowing horizontal mirror horizon line
    pushQuadV(m_glow, 0.0f, horizonY - 4.0f, frame.width, horizonY + 4.0f,
              0.20f, 0.72f, 1.0f, 0.0f,
              0.20f, 0.72f, 1.0f, 0.16f);
    pushQuadV(m_body, gap, horizonY - 1.0f, frame.width - gap, horizonY + 1.0f,
              0.42f, 0.80f, 1.0f, 0.55f,
              0.42f, 0.80f, 1.0f, 0.55f);

    for (int i = 0; i < count; ++i) {
        const float lvl = m_smooth[i];
        const float x = gap + static_cast<float>(i) * (barW + gap);
        const float barH = std::max(2.5f, lvl * maxMainH);
        const float top = horizonY - barH;
        const float reflH = std::max(1.5f, lvl * maxReflH);
        const float* c = kNeon8[std::min(7, (i * 8) / count)];

        // Soft neon aura behind upper bar
        pushQuadV(m_glow, x - 2.5f, top - 2.5f, x + barW + 2.5f, horizonY,
                  c[0], c[1], c[2], 0.18f,
                  c[0] * 0.5f, c[1] * 0.5f, c[2] * 0.5f, 0.05f);

        // Main bar above horizon
        pushQuadV(m_body, x, top, x + barW, horizonY - 1.0f,
                  std::min(1.0f, c[0] * 1.2f + 0.18f),
                  std::min(1.0f, c[1] * 1.2f + 0.18f),
                  std::min(1.0f, c[2] * 1.2f + 0.18f), 0.98f,
                  c[0] * 0.55f, c[1] * 0.55f, c[2] * 0.65f, 0.95f);

        // Glass left highlight
        if (barW >= 5.0f && barH > 10.0f) {
            pushQuadV(m_body, x + 2.0f, top + 3.0f, x + 3.5f, horizonY - 3.0f,
                      1.0f, 1.0f, 1.0f, 0.30f,
                      1.0f, 1.0f, 1.0f, 0.06f);
        }

        // Mirror reflection below horizon (bright near floor -> fading transparently to 0)
        pushQuadV(m_body, x, horizonY + 1.5f, x + barW, horizonY + 1.5f + reflH,
                  c[0] * 0.85f, c[1] * 0.85f, c[2] * 0.90f, 0.42f,
                  c[0] * 0.30f, c[1] * 0.30f, c[2] * 0.40f, 0.00f);
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

} // namespace beyco
