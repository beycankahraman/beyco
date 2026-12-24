// SPDX-License-Identifier: MIT
#include "styles/StyleMatrixAndStereo.h"

#include <algorithm>
#include <cmath>

namespace beyco {

namespace {
constexpr float kAurora8[8][3] = {
    {0.00f, 0.95f, 0.72f},
    {0.00f, 0.82f, 0.95f},
    {0.05f, 0.62f, 1.00f},
    {0.30f, 0.45f, 1.00f},
    {0.58f, 0.32f, 1.00f},
    {0.82f, 0.25f, 0.92f},
    {1.00f, 0.28f, 0.68f},
    {1.00f, 0.48f, 0.38f},
};

void clearBlack(QOpenGLFunctions_3_3_Core& gl, float opacity) {
    const float bgA = std::clamp(opacity, 0.20f, 1.0f);
    gl.glClearColor(0.0f, 0.0f, 0.0f, bgA);
    gl.glClear(GL_COLOR_BUFFER_BIT);
}

void ledRowColor(float frac, float& r, float& g, float& b) noexcept {
    if (frac < 0.45f) {
        const float t = frac / 0.45f;
        r = 0.02f;
        g = 0.92f - t * 0.12f;
        b = 0.48f + t * 0.52f; // emerald -> cyan
    } else if (frac < 0.78f) {
        const float t = (frac - 0.45f) / 0.33f;
        r = 0.02f + t * 0.72f;
        g = 0.80f - t * 0.52f;
        b = 1.00f; // cyan -> violet
    } else {
        const float t = (frac - 0.78f) / 0.22f;
        r = 0.74f + t * 0.26f;
        g = 0.28f + t * 0.04f;
        b = 1.00f - t * 0.62f; // violet -> hot coral/red
    }
}
} // namespace

// ============================================================
// 10. StyleLedMatrix (Row x Column LED Bricks + Peak Brick)
// ============================================================

bool StyleLedMatrix::initialize(QOpenGLFunctions_3_3_Core& gl) {
    const std::size_t maxV = static_cast<std::size_t>(kMaxBars) * (kRows + 2) * 6;
    m_verts.reserve(maxV);
    m_smooth.fill(0.0f);
    m_peaks.fill(0.0f);
    m_peakHold.fill(0.0f);
    return m_mesh.init(gl, maxV);
}

void StyleLedMatrix::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleLedMatrix::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.74f, 0.18f);

    const float gapX = std::max(2.5f, std::min(6.0f, frame.width / (count * 8.0f)));
    const float barW = (frame.width - gapX * (count + 1)) / static_cast<float>(count);
    if (barW <= 1.0f) return;

    const float padTop = frame.height * 0.05f;
    const float padBot = frame.height * 0.03f;
    const float usableH = frame.height - padTop - padBot;
    const float gapY = std::max(2.0f, usableH / (kRows * 4.5f));
    const float cellH = (usableH - gapY * (kRows - 1)) / static_cast<float>(kRows);
    if (cellH <= 1.0f) return;

    m_verts.clear();
    for (int i = 0; i < count; ++i) {
        const float lvl = m_smooth[i];
        if (lvl > m_peaks[i]) {
            m_peaks[i] = lvl;
            m_peakHold[i] = 0.28f;
        } else if (m_peakHold[i] > 0.0f) {
            m_peakHold[i] -= frame.dtSeconds;
        } else {
            m_peaks[i] = std::max(0.0f, m_peaks[i] - frame.dtSeconds * 0.80f);
        }

        const int litRows = static_cast<int>(std::round(lvl * kRows));
        const int peakRow = std::clamp(static_cast<int>(std::round(m_peaks[i] * kRows)) - 1, -1, kRows - 1);
        const float x = gapX + static_cast<float>(i) * (barW + gapX);

        for (int r = 0; r < kRows; ++r) {
            const float yBot = frame.height - padBot - static_cast<float>(r) * (cellH + gapY);
            const float yTop = yBot - cellH;

            if (r < litRows) {
                float cr, cg, cb;
                ledRowColor(static_cast<float>(r) / static_cast<float>(kRows - 1), cr, cg, cb);
                pushQuadV(m_verts, x, yTop, x + barW, yBot,
                          std::min(1.0f, cr * 1.15f), std::min(1.0f, cg * 1.15f), std::min(1.0f, cb * 1.15f), 0.96f,
                          cr * 0.82f, cg * 0.82f, cb * 0.82f, 0.96f);
            } else if (r == peakRow && m_peaks[i] > 0.03f) {
                pushQuadV(m_verts, x, yTop, x + barW, yBot,
                          0.98f, 0.99f, 1.00f, 0.98f,
                          0.82f, 0.94f, 1.00f, 0.95f);
            } else {
                // Subtle unlit LED matrix slot
                pushQuadV(m_verts, x, yTop, x + barW, yBot,
                          0.14f, 0.18f, 0.26f, 0.14f,
                          0.10f, 0.14f, 0.20f, 0.14f);
            }
        }
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_verts, false);
    shader.unbind(gl);
}

// ============================================================
// 11. StyleLedMirror (65/35 Mirror LED Matrix)
// ============================================================

bool StyleLedMirror::initialize(QOpenGLFunctions_3_3_Core& gl) {
    const std::size_t maxV = static_cast<std::size_t>(kMaxBars) * (kMainRows + kReflRows) * 6 + 12;
    m_verts.reserve(maxV);
    m_smooth.fill(0.0f);
    return m_mesh.init(gl, maxV);
}

void StyleLedMirror::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleLedMirror::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.62f, 0.15f);

    const float gapX = std::max(2.5f, std::min(6.0f, frame.width / (count * 8.0f)));
    const float barW = (frame.width - gapX * (count + 1)) / static_cast<float>(count);
    if (barW <= 1.0f) return;

    const float horizonY = frame.height * 0.65f; // 35% mirror area below
    const float mainUsableH = horizonY * 0.92f;
    const float gapY = std::max(2.0f, mainUsableH / (kMainRows * 4.5f));
    const float cellH = (mainUsableH - gapY * (kMainRows - 1)) / static_cast<float>(kMainRows);
    const float reflUsableH = (frame.height - horizonY) * 0.92f;
    const float reflCellH = (reflUsableH - gapY * (kReflRows - 1)) / static_cast<float>(kReflRows);
    if (cellH <= 1.0f || reflCellH <= 1.0f) return;

    m_verts.clear();
    // Horizon mirror line
    pushQuadV(m_verts, gapX, horizonY - 1.0f, frame.width - gapX, horizonY + 1.0f,
              0.30f, 0.82f, 1.00f, 0.50f,
              0.30f, 0.82f, 1.00f, 0.50f);

    for (int i = 0; i < count; ++i) {
        const float lvl = m_smooth[i];
        const int litMain = static_cast<int>(std::round(lvl * kMainRows));
        const int litRefl = static_cast<int>(std::round(lvl * kReflRows));
        const float x = gapX + static_cast<float>(i) * (barW + gapX);
        const float* c = kAurora8[std::min(7, (i * 8) / count)];

        // Upper LED blocks
        for (int r = 0; r < kMainRows; ++r) {
            const float yBot = horizonY - 3.0f - static_cast<float>(r) * (cellH + gapY);
            const float yTop = yBot - cellH;
            if (r < litMain) {
                const float boost = 0.85f + 0.35f * (static_cast<float>(r) / static_cast<float>(kMainRows));
                pushQuadV(m_verts, x, yTop, x + barW, yBot,
                          std::min(1.0f, c[0] * boost), std::min(1.0f, c[1] * boost), std::min(1.0f, c[2] * boost), 0.96f,
                          c[0] * 0.72f, c[1] * 0.72f, c[2] * 0.78f, 0.96f);
            } else {
                pushQuadV(m_verts, x, yTop, x + barW, yBot,
                          0.12f, 0.16f, 0.24f, 0.10f,
                          0.10f, 0.14f, 0.20f, 0.10f);
            }
        }

        // Mirror LED blocks below horizon (fading cleanly downward)
        for (int r = 0; r < litRefl; ++r) {
            const float yTop = horizonY + 3.0f + static_cast<float>(r) * (reflCellH + gapY);
            const float yBot = yTop + reflCellH;
            const float prog = static_cast<float>(r) / static_cast<float>(kReflRows);
            const float alpha = 0.44f * (1.0f - prog) * (1.0f - prog);
            pushQuadV(m_verts, x, yTop, x + barW, yBot,
                      c[0] * 0.85f, c[1] * 0.85f, c[2] * 0.90f, alpha,
                      c[0] * 0.55f, c[1] * 0.55f, c[2] * 0.65f, alpha * 0.65f);
        }
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_verts, false);
    shader.unbind(gl);
}

// ============================================================
// 12. StyleHorizontalMirror (Center-out Horizontal Mirrored Wave)
// ============================================================

bool StyleHorizontalMirror::initialize(QOpenGLFunctions_3_3_Core& gl) {
    m_glow.reserve(kMaxBars * 12 + 6);
    m_body.reserve(kMaxBars * 24 + 6);
    m_smooth.fill(0.0f);
    return m_mesh.init(gl, kMaxBars * 24 + 6);
}

void StyleHorizontalMirror::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleHorizontalMirror::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.52f, 0.13f);

    const float gapY = std::max(2.0f, std::min(5.0f, frame.height / (count * 8.0f)));
    const float barH = (frame.height - gapY * (count + 1)) / static_cast<float>(count);
    if (barH <= 0.5f) return;

    const float centerX = frame.width * 0.5f;
    const float maxHalfW = centerX * 0.92f;

    m_glow.clear();
    m_body.clear();

    // Glowing vertical center mirror spine
    pushQuadH(m_glow, centerX - 4.0f, 0.0f, centerX + 4.0f, frame.height,
              0.20f, 0.80f, 1.00f, 0.0f,
              0.20f, 0.80f, 1.00f, 0.18f);
    pushQuadV(m_body, centerX - 1.0f, gapY, centerX + 1.0f, frame.height - gapY,
              0.50f, 0.90f, 1.00f, 0.55f,
              0.50f, 0.90f, 1.00f, 0.55f);

    for (int i = 0; i < count; ++i) {
        // Bass at bottom, treble at top
        const float lvl = m_smooth[i];
        const float yBot = frame.height - gapY - static_cast<float>(i) * (barH + gapY);
        const float yTop = yBot - barH;
        const float w = std::max(3.0f, lvl * maxHalfW);
        const float* c = kAurora8[std::min(7, (i * 8) / count)];

        const float tipR = std::min(1.0f, c[0] * 1.25f + 0.18f);
        const float tipG = std::min(1.0f, c[1] * 1.25f + 0.18f);
        const float tipB = std::min(1.0f, c[2] * 1.25f + 0.18f);

        // Glow spanning both mirrored wings
        pushQuadH(m_glow, centerX - w - 3.0f, yTop - 2.0f, centerX + w + 3.0f, yBot + 2.0f,
                  c[0], c[1], c[2], 0.16f,
                  c[0], c[1], c[2], 0.16f);

        // Right wing (center -> right)
        pushQuadH(m_body, centerX + 1.5f, yTop, centerX + 1.5f + w, yBot,
                  c[0] * 0.42f, c[1] * 0.42f, c[2] * 0.52f, 0.95f,
                  tipR, tipG, tipB, 0.98f);
        // Right tip cap
        pushQuadV(m_body, centerX + 1.5f + std::max(0.0f, w - 3.0f), yTop, centerX + 1.5f + w, yBot,
                  0.92f, 1.0f, 1.0f, 0.95f,
                  0.92f, 1.0f, 1.0f, 0.95f);

        // Left mirrored wing (left -> center)
        pushQuadH(m_body, centerX - 1.5f - w, yTop, centerX - 1.5f, yBot,
                  tipR, tipG, tipB, 0.98f,
                  c[0] * 0.42f, c[1] * 0.42f, c[2] * 0.52f, 0.95f);
        // Left tip cap
        pushQuadV(m_body, centerX - 1.5f - w, yTop, centerX - 1.5f - std::max(0.0f, w - 3.0f), yBot,
                  0.92f, 1.0f, 1.0f, 0.95f,
                  0.92f, 1.0f, 1.0f, 0.95f);
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

// ============================================================
// 13. StyleStereoHorizontal (TRUE STEREO: Left edge -> center <- Right edge)
// ============================================================

bool StyleStereoHorizontal::initialize(QOpenGLFunctions_3_3_Core& gl) {
    m_glow.reserve(kMaxBars * 12 + 6);
    m_body.reserve(kMaxBars * 24 + 6);
    m_smoothL.fill(0.0f);
    m_smoothR.fill(0.0f);
    return m_mesh.init(gl, kMaxBars * 24 + 6);
}

void StyleStereoHorizontal::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleStereoHorizontal::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* srcL = frame.leftTargets ? frame.leftTargets : frame.levels;
    const float* srcR = frame.rightTargets ? frame.rightTargets : frame.levels;
    smoothLevels(srcL, m_smoothL, count, frame.dtSeconds, 0.60f, 0.15f);
    smoothLevels(srcR, m_smoothR, count, frame.dtSeconds, 0.60f, 0.15f);

    const float gapY = std::max(2.0f, std::min(5.0f, frame.height / (count * 8.0f)));
    const float barH = (frame.height - gapY * (count + 1)) / static_cast<float>(count);
    if (barH <= 0.5f) return;

    const float centerX = frame.width * 0.5f;
    const float maxSideW = centerX * 0.94f;

    m_glow.clear();
    m_body.clear();

    // Subtle center seam where L and R meet
    pushQuadV(m_body, centerX - 0.75f, gapY, centerX + 0.75f, frame.height - gapY,
              0.35f, 0.45f, 0.65f, 0.25f,
              0.35f, 0.45f, 0.65f, 0.25f);

    for (int i = 0; i < count; ++i) {
        // Bass at bottom facing each other, treble at top facing each other!
        const float yBot = frame.height - gapY - static_cast<float>(i) * (barH + gapY);
        const float yTop = yBot - barH;
        const float t = static_cast<float>(i) / static_cast<float>(std::max(1, count - 1));

        // Left channel color: Mint -> Cyan -> Electric Blue
        const float lr = 0.02f + t * 0.28f;
        const float lg = 0.95f - t * 0.35f;
        const float lb = 0.72f + t * 0.28f;

        // Right channel color: Coral Orange -> Rose Pink -> Vivid Violet
        const float rr = 1.00f - t * 0.35f;
        const float rg = 0.42f - t * 0.18f;
        const float rb = 0.32f + t * 0.68f;

        const float wL = std::max(3.0f, m_smoothL[i] * maxSideW);
        const float wR = std::max(3.0f, m_smoothR[i] * maxSideW);

        // Left bar: grows from left edge (x = 4) rightward toward center
        const float xL0 = 4.0f;
        const float xL1 = xL0 + wL;
        pushQuadH(m_glow, xL0, yTop - 2.0f, xL1 + 3.0f, yBot + 2.0f,
                  lr * 0.35f, lg * 0.35f, lb * 0.35f, 0.08f,
                  lr, lg, lb, 0.22f);
        pushQuadH(m_body, xL0, yTop, xL1, yBot,
                  lr * 0.38f, lg * 0.38f, lb * 0.48f, 0.94f,
                  std::min(1.0f, lr * 1.25f + 0.15f), std::min(1.0f, lg * 1.25f + 0.15f), std::min(1.0f, lb * 1.25f + 0.15f), 0.98f);
        pushQuadV(m_body, std::max(xL0, xL1 - 3.0f), yTop, xL1, yBot,
                  0.88f, 1.0f, 1.0f, 0.96f,
                  0.88f, 1.0f, 1.0f, 0.96f);

        // Right bar: grows from right edge (x = width - 4) leftward toward center
        const float xR1 = frame.width - 4.0f;
        const float xR0 = xR1 - wR;
        pushQuadH(m_glow, xR0 - 3.0f, yTop - 2.0f, xR1, yBot + 2.0f,
                  rr, rg, rb, 0.22f,
                  rr * 0.35f, rg * 0.35f, rb * 0.35f, 0.08f);
        pushQuadH(m_body, xR0, yTop, xR1, yBot,
                  std::min(1.0f, rr * 1.25f + 0.15f), std::min(1.0f, rg * 1.25f + 0.15f), std::min(1.0f, rb * 1.25f + 0.15f), 0.98f,
                  rr * 0.38f, rg * 0.38f, rb * 0.48f, 0.94f);
        pushQuadV(m_body, xR0, yTop, std::min(xR1, xR0 + 3.0f), yBot,
                  1.0f, 0.92f, 0.96f, 0.96f,
                  1.0f, 0.92f, 0.96f, 0.96f);
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

// ============================================================
// 14. StyleStereoMirror (TRUE STEREO Dual-Wing + 65/35 Mirror Reflection)
// ============================================================

bool StyleStereoMirror::initialize(QOpenGLFunctions_3_3_Core& gl) {
    m_glow.reserve(kMaxBars * 12 + 6);
    m_body.reserve(kMaxBars * 36 + 12);
    m_smoothL.fill(0.0f);
    m_smoothR.fill(0.0f);
    return m_mesh.init(gl, kMaxBars * 36 + 12);
}

void StyleStereoMirror::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleStereoMirror::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* srcL = frame.leftTargets ? frame.leftTargets : frame.levels;
    const float* srcR = frame.rightTargets ? frame.rightTargets : frame.levels;
    smoothLevels(srcL, m_smoothL, count, frame.dtSeconds, 0.54f, 0.13f);
    smoothLevels(srcR, m_smoothR, count, frame.dtSeconds, 0.54f, 0.13f);

    // Total 2*count vertical bars: Left wing (count bars) + Right wing (count bars)
    // Bass sits next to center seam, treble fans outward to left & right edges!
    const float centerX = frame.width * 0.5f;
    const float centerGap = 6.0f;
    const float halfW = centerX - centerGap * 0.5f - 4.0f;
    const float gap = std::max(1.5f, std::min(4.0f, halfW / (count * 7.5f)));
    const float barW = (halfW - gap * (count - 1)) / static_cast<float>(count);
    if (barW <= 0.5f) return;

    const float horizonY = frame.height * 0.65f;
    const float maxMainH = horizonY * 0.90f;
    const float maxReflH = (frame.height - horizonY) * 0.90f;

    m_glow.clear();
    m_body.clear();

    // Horizon mirror line + subtle center stereo divider
    pushQuadV(m_body, 4.0f, horizonY - 1.0f, frame.width - 4.0f, horizonY + 1.0f,
              0.38f, 0.72f, 0.95f, 0.50f,
              0.38f, 0.72f, 0.95f, 0.50f);
    pushQuadV(m_body, centerX - 0.75f, horizonY - maxMainH, centerX + 0.75f, horizonY + maxReflH * 0.6f,
              0.50f, 0.60f, 0.85f, 0.18f,
              0.50f, 0.60f, 0.85f, 0.04f);

    auto drawWingBar = [&](float x, float lvl, float r, float g, float b) {
        const float barH = std::max(2.5f, lvl * maxMainH);
        const float top = horizonY - barH;
        const float reflH = std::max(1.5f, lvl * maxReflH);

        pushQuadV(m_glow, x - 2.0f, top - 2.0f, x + barW + 2.0f, horizonY,
                  r, g, b, 0.18f,
                  r * 0.4f, g * 0.4f, b * 0.4f, 0.04f);

        pushQuadV(m_body, x, top, x + barW, horizonY - 1.0f,
                  std::min(1.0f, r * 1.25f + 0.18f),
                  std::min(1.0f, g * 1.25f + 0.18f),
                  std::min(1.0f, b * 1.25f + 0.18f), 0.98f,
                  r * 0.48f, g * 0.48f, b * 0.58f, 0.95f);

        // Downward mirror reflection
        pushQuadV(m_body, x, horizonY + 1.5f, x + barW, horizonY + 1.5f + reflH,
                  r * 0.85f, g * 0.85f, b * 0.90f, 0.42f,
                  r * 0.25f, g * 0.25f, b * 0.35f, 0.00f);
    };

    for (int i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(std::max(1, count - 1));
        const float offset = centerGap * 0.5f + static_cast<float>(i) * (barW + gap);

        // Left Wing (extends leftward from center): Mint -> Cyan -> Cobalt
        const float lr = 0.00f + t * 0.32f;
        const float lg = 0.96f - t * 0.42f;
        const float lb = 0.72f + t * 0.28f;
        drawWingBar(centerX - offset - barW, m_smoothL[i], lr, lg, lb);

        // Right Wing (extends rightward from center): Amber/Coral -> Rose -> Vivid Violet
        const float rr = 1.00f - t * 0.32f;
        const float rg = 0.48f - t * 0.22f;
        const float rb = 0.32f + t * 0.68f;
        drawWingBar(centerX + offset, m_smoothR[i], rr, rg, rb);
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

} // namespace beyco
