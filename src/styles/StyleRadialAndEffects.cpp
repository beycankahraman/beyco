// SPDX-License-Identifier: MIT
#include "styles/StyleRadialAndEffects.h"

#include <algorithm>
#include <cmath>

namespace beyco {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

void clearPureBlack(QOpenGLFunctions_3_3_Core& gl, float opacity) {
    const float bgA = std::clamp(opacity, 0.20f, 1.0f);
    gl.glClearColor(0.0f, 0.0f, 0.0f, bgA);
    gl.glClear(GL_COLOR_BUFFER_BIT);
}

// Smooth HSV-to-RGB helper for 360-degree spectral rings & mandalas
void hsvToRgb(float h, float s, float v, float& r, float& g, float& b) noexcept {
    h = h - std::floor(h);
    const float h6 = h * 6.0f;
    const int sector = static_cast<int>(h6) % 6;
    const float f = h6 - std::floor(h6);
    const float p = v * (1.0f - s);
    const float q = v * (1.0f - f * s);
    const float t = v * (1.0f - (1.0f - f) * s);
    switch (sector) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
    }
}

// Mirrors bar index seamlessly around 360 degrees (0 -> N-1 -> 0) so there is no seam at 0/2pi
float sampleMirroredBand(const std::array<float, IVisualizerStyle::kMaxBars>& levels, int count, float normAngle) noexcept {
    const float t = normAngle - std::floor(normAngle);
    const float mirrored = (t <= 0.5f) ? (t * 2.0f) : ((1.0f - t) * 2.0f);
    const float fIdx = mirrored * static_cast<float>(std::max(1, count - 1));
    const int i0 = std::clamp(static_cast<int>(fIdx), 0, count - 1);
    const int i1 = std::min(count - 1, i0 + 1);
    const float frac = fIdx - static_cast<float>(i0);
    return levels[i0] * (1.0f - frac) + levels[i1] * frac;
}

float averageBass(const std::array<float, IVisualizerStyle::kMaxBars>& levels, int count) noexcept {
    const int n = std::max(1, std::min(count, std::max(3, count / 5)));
    float sum = 0.0f;
    for (int i = 0; i < n; ++i) sum += levels[i];
    return sum / static_cast<float>(n);
}
} // namespace

// ============================================================
// 15. StyleLightningRing (Rotating Plasma Circle + Branching Lightning Bolts)
// ============================================================

float StyleLightningRing::rand01(uint32_t& state) const noexcept {
    uint32_t x = state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

bool StyleLightningRing::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 18000;
    m_glow.reserve(kMaxV);
    m_core.reserve(kMaxV);
    m_smooth.fill(0.0f);
    for (auto& b : m_bolts) b.active = false;
    m_activeBolts = 0;
    m_rotation = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleLightningRing::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleLightningRing::emitBranch(float x0, float y0, float angle, float len, float width,
                                    int segs, float alpha, float r, float g, float b,
                                    uint32_t& rng, int depth) {
    float cx = x0;
    float cy = y0;
    float curAng = angle;
    const float segLen = len / static_cast<float>(std::max(1, segs));

    for (int s = 0; s < segs; ++s) {
        const float prog0 = static_cast<float>(s) / static_cast<float>(segs);
        const float prog1 = static_cast<float>(s + 1) / static_cast<float>(segs);

        // Jagged plasma deflection
        const float jitter = (rand01(rng) * 2.0f - 1.0f) * (0.42f + 0.20f * depth);
        curAng = angle + jitter;
        const float nx = cx + std::cos(curAng) * segLen;
        const float ny = cy + std::sin(curAng) * segLen;

        const float a0 = alpha * (1.0f - prog0 * 0.72f);
        const float a1 = alpha * (1.0f - prog1 * 0.72f);
        const float w = width * (1.0f - prog0 * 0.55f);

        // Outer electric plasma glow
        pushSegment(m_glow, cx, cy, nx, ny, w * 3.6f,
                    r, g, b, a0 * 0.34f,
                    r, g, b, a1 * 0.22f);
        pushSegment(m_glow, cx, cy, nx, ny, w * 1.8f,
                    r * 0.85f + 0.15f, g * 0.85f + 0.15f, 1.0f, a0 * 0.55f,
                    r, g, b, a1 * 0.40f);
        // Razor white-hot core
        pushSegment(m_core, cx, cy, nx, ny, std::max(0.8f, w * 0.65f),
                    0.96f, 0.99f, 1.00f, a0,
                    0.82f, 0.94f, 1.00f, a1);

        // Spawn forked sub-branches along main bolt
        if (depth < 2 && s > 0 && s < segs - 1 && rand01(rng) < (depth == 0 ? 0.42f : 0.25f)) {
            const float sign = (rand01(rng) < 0.5f) ? -1.0f : 1.0f;
            const float forkAngle = curAng + sign * (0.35f + rand01(rng) * 0.55f);
            const float forkLen = len * (0.38f + rand01(rng) * 0.24f) * (1.0f - prog0 * 0.5f);
            emitBranch(nx, ny, forkAngle, forkLen, w * 0.70f, std::max(3, segs - 2),
                       alpha * 0.80f, r, g, b, rng, depth + 1);
        }

        cx = nx;
        cy = ny;
    }
}

void StyleLightningRing::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearPureBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.72f, 0.16f);

    const float cx = frame.width * 0.5f;
    const float cy = frame.height * 0.5f;
    const float minDim = std::min(frame.width, frame.height);
    const float bass = averageBass(m_smooth, count);

    // Ring rotates smoothly and accelerates slightly with bass energy
    m_rotation += frame.dtSeconds * (0.45f + bass * 0.95f);
    if (m_rotation > kTwoPi) m_rotation -= kTwoPi;

    const float baseR = minDim * (0.17f + bass * 0.055f);
    const float maxBoltLen = minDim * 0.30f;

    // Update existing lightning bolts & spawn new branching bolts on active bands
    m_activeBolts = 0;
    for (auto& b : m_bolts) {
        if (!b.active) continue;
        b.life -= frame.dtSeconds;
        b.angle += frame.dtSeconds * (0.45f + bass * 0.95f);
        if (b.life <= 0.0f) {
            b.active = false;
        } else {
            ++m_activeBolts;
        }
    }

    for (int i = 0; i < count; ++i) {
        const float lvl = m_smooth[i];
        if (lvl > 0.34f && rand01(m_rng) < lvl * 0.28f) {
            for (auto& b : m_bolts) {
                if (b.active) continue;
                const float frac = static_cast<float>(i) / static_cast<float>(count);
                b.angle = m_rotation + frac * kTwoPi + (rand01(m_rng) - 0.5f) * 0.25f;
                b.length = maxBoltLen * (0.35f + lvl * 0.78f);
                b.maxLife = 0.14f + rand01(m_rng) * 0.18f;
                b.life = b.maxLife;
                b.seed = (m_rng ^ (static_cast<uint32_t>(i + 1) * 2654435761u)) | 1u;
                // Electric cyan -> indigo -> magenta plasma palette
                const float hue = 0.52f + frac * 0.30f;
                hsvToRgb(hue, 0.82f, 1.0f, b.r, b.g, b.b);
                b.active = true;
                ++m_activeBolts;
                break;
            }
        }
    }

    m_glow.clear();
    m_core.clear();

    // 1. Rotating undulating electric ring (96 segments)
    constexpr int kRingSegs = 96;
    float prevX = 0.0f, prevY = 0.0f;
    float prevR = 0.2f, prevG = 0.85f, prevB = 1.0f;
    for (int s = 0; s <= kRingSegs; ++s) {
        const float frac = static_cast<float>(s % kRingSegs) / static_cast<float>(kRingSegs);
        const float ang = m_rotation + frac * kTwoPi;
        const float band = sampleMirroredBand(m_smooth, count, frac);
        const float ripple = std::sin(frac * kTwoPi * 6.0f - m_rotation * 5.0f) * (3.0f + band * 10.0f);
        const float rad = baseR + band * minDim * 0.045f + ripple;

        const float px = cx + std::cos(ang) * rad;
        const float py = cy + std::sin(ang) * rad;
        float cr, cg, cb;
        hsvToRgb(0.50f + frac * 0.32f, 0.80f, 1.0f, cr, cg, cb);

        if (s > 0) {
            pushSegment(m_glow, prevX, prevY, px, py, 9.0f + band * 7.0f,
                        prevR, prevG, prevB, 0.24f, cr, cg, cb, 0.24f);
            pushSegment(m_glow, prevX, prevY, px, py, 4.0f + band * 3.0f,
                        prevR, prevG, prevB, 0.50f, cr, cg, cb, 0.50f);
            pushSegment(m_core, prevX, prevY, px, py, 1.6f + band * 1.4f,
                        0.92f, 0.98f, 1.0f, 0.98f, 0.92f, 0.98f, 1.0f, 0.98f);
        }
        prevX = px; prevY = py;
        prevR = cr; prevG = cg; prevB = cb;
    }

    // 2. Branching lightning bolts erupting around the rotating ring
    for (const auto& b : m_bolts) {
        if (!b.active) continue;
        const float alpha = std::clamp(b.life / b.maxLife, 0.0f, 1.0f);
        const float sx = cx + std::cos(b.angle) * baseR;
        const float sy = cy + std::sin(b.angle) * baseR;
        uint32_t localRng = b.seed;
        emitBranch(sx, sy, b.angle, b.length, 2.2f, 7, alpha, b.r, b.g, b.b, localRng, 0);
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_core, false);
    shader.unbind(gl);
}

// ============================================================
// 16. StyleCircularSpectrum (Minimalist Neon Circular Bar Ring — 1.webp)
// ============================================================

bool StyleCircularSpectrum::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 3600;
    m_glow.reserve(kMaxV);
    m_body.reserve(kMaxV);
    m_smooth.fill(0.0f);
    m_rotation = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleCircularSpectrum::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleCircularSpectrum::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearPureBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.60f, 0.14f);

    const float cx = frame.width * 0.5f;
    const float cy = frame.height * 0.5f;
    const float minDim = std::min(frame.width, frame.height);
    const float bass = averageBass(m_smooth, count);

    m_rotation += frame.dtSeconds * 0.16f;
    if (m_rotation > kTwoPi) m_rotation -= kTwoPi;

    const int spokes = std::clamp(count * 3, 48, 150);
    const float baseR = minDim * (0.21f + bass * 0.025f);
    const float maxBarLen = minDim * 0.22f;
    const float circumference = kTwoPi * baseR;
    const float halfW = std::max(1.2f, (circumference / static_cast<float>(spokes)) * 0.34f);

    m_glow.clear();
    m_body.clear();

    // Inner clean spectral ring
    float px = 0.0f, py = 0.0f, pr = 0.0f, pg = 0.9f, pb = 0.8f;
    for (int s = 0; s <= spokes; ++s) {
        const float frac = static_cast<float>(s % spokes) / static_cast<float>(spokes);
        const float ang = -kPi * 0.5f + m_rotation + frac * kTwoPi;
        const float ca = std::cos(ang);
        const float sa = std::sin(ang);
        const float x = cx + ca * baseR;
        const float y = cy + sa * baseR;

        // 1.webp inspired palette: Mint top -> Coral/Pink -> Violet -> Magenta
        float r, g, b;
        hsvToRgb(0.45f + frac * 0.62f, 0.82f, 1.0f, r, g, b);

        if (s > 0) {
            pushSegment(m_body, px, py, x, y, 1.8f, pr, pg, pb, 0.92f, r, g, b, 0.92f);
        }
        px = x; py = y; pr = r; pg = g; pb = b;

        if (s < spokes) {
            const float lvl = sampleMirroredBand(m_smooth, count, frac);
            const float len = std::max(2.0f, lvl * maxBarLen);

            pushRadialBar(m_glow, cx, cy, ca, sa, baseR - 1.0f, baseR + len + 4.0f, halfW * 1.9f,
                          r, g, b, 0.14f, r, g, b, 0.04f);
            pushRadialBar(m_body, cx, cy, ca, sa, baseR, baseR + len, halfW,
                          r * 0.75f, g * 0.75f, b * 0.85f, 0.96f,
                          std::min(1.0f, r + 0.18f), std::min(1.0f, g + 0.18f), std::min(1.0f, b + 0.18f), 0.98f);
        }
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

// ============================================================
// 17. StyleRadialDots (Circular Dotted Equalizer — Alamy vector concept)
// ============================================================

bool StyleRadialDots::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = static_cast<std::size_t>(kMaxSpokes) * kDotsPerSpoke * 6;
    m_verts.reserve(kMaxV);
    m_smooth.fill(0.0f);
    m_rotation = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleRadialDots::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleRadialDots::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearPureBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.65f, 0.16f);

    const float cx = frame.width * 0.5f;
    const float cy = frame.height * 0.5f;
    const float minDim = std::min(frame.width, frame.height);
    const float bass = averageBass(m_smooth, count);

    m_rotation += frame.dtSeconds * 0.10f;
    if (m_rotation > kTwoPi) m_rotation -= kTwoPi;

    const int spokes = std::clamp(count * 3, 60, kMaxSpokes);
    const float innerR = minDim * (0.19f + bass * 0.02f);
    const float maxSpan = minDim * 0.25f;
    const float stepR = maxSpan / static_cast<float>(kDotsPerSpoke);
    const float dotLen = stepR * 0.64f;
    const float dotHalfW = std::max(1.3f, (kTwoPi * innerR / static_cast<float>(spokes)) * 0.30f);

    m_verts.clear();
    for (int s = 0; s < spokes; ++s) {
        const float frac = static_cast<float>(s) / static_cast<float>(spokes);
        const float ang = m_rotation + frac * kTwoPi;
        const float ca = std::cos(ang);
        const float sa = std::sin(ang);

        const float lvl = sampleMirroredBand(m_smooth, count, frac);
        const int litDots = std::max(2, static_cast<int>(std::round(lvl * kDotsPerSpoke)));

        for (int d = 0; d < litDots; ++d) {
            const float df = static_cast<float>(d) / static_cast<float>(kDotsPerSpoke - 1);
            const float r0 = innerR + static_cast<float>(d) * stepR;
            const float r1 = r0 + dotLen;

            // Signature Violet -> Magenta -> Hot Pink -> Golden Orange radial gradient
            float cr, cg, cb;
            if (df < 0.45f) {
                const float t = df / 0.45f;
                cr = 0.32f + t * 0.58f;
                cg = 0.08f + t * 0.04f;
                cb = 1.00f - t * 0.15f; // violet -> magenta
            } else if (df < 0.78f) {
                const float t = (df - 0.45f) / 0.33f;
                cr = 0.90f + t * 0.10f;
                cg = 0.12f + t * 0.26f;
                cb = 0.85f - t * 0.65f; // magenta -> hot coral
            } else {
                const float t = (df - 0.78f) / 0.22f;
                cr = 1.00f;
                cg = 0.38f + t * 0.48f;
                cb = 0.20f - t * 0.15f; // coral -> bright amber/gold tips
            }

            // Slight tangential widening as radius grows keeps dots square-ish
            const float hw = dotHalfW * (1.0f + df * 0.45f);
            pushRadialBar(m_verts, cx, cy, ca, sa, r0, r1, hw,
                          cr, cg, cb, 0.96f, cr, cg, cb, 0.96f);
        }
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_verts, false);
    shader.unbind(gl);
}

// ============================================================
// 18. StyleKickPump (Pulsing Center Core + Radial Ring + Stars + Wave — kick-pump.jpg)
// ============================================================

bool StyleKickPump::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 6500;
    m_glow.reserve(kMaxV);
    m_body.reserve(kMaxV);
    m_smooth.fill(0.0f);
    m_time = 0.0f;
    m_bassSmooth = 0.0f;

    uint32_t rng = 0x12345678u;
    auto rnd = [&]() {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return static_cast<float>(rng & 0xFFFFu) / 65536.0f;
    };
    for (auto& st : m_stars) {
        st.angle = rnd() * kTwoPi;
        st.dist = 0.12f + rnd() * 1.15f;
        st.speed = 0.03f + rnd() * 0.09f;
        st.size = 1.1f + rnd() * 2.0f;
    }
    return m_mesh.init(gl, kMaxV);
}

void StyleKickPump::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleKickPump::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearPureBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.56f, 0.14f);

    const float cx = frame.width * 0.5f;
    const float cy = frame.height * 0.48f;
    const float minDim = std::min(frame.width, frame.height);
    const float maxDim = std::max(frame.width, frame.height);
    const float bass = averageBass(m_smooth, count);
    m_bassSmooth += (bass - m_bassSmooth) * std::clamp(frame.dtSeconds * 16.0f, 0.05f, 0.6f);
    m_time += frame.dtSeconds;

    m_glow.clear();
    m_body.clear();

    // 1. Drifting starfield particles accelerating slightly on bass kicks
    for (auto& st : m_stars) {
        st.dist += frame.dtSeconds * st.speed * (1.0f + m_bassSmooth * 3.5f);
        if (st.dist > 1.25f) st.dist = 0.10f;
        const float sx = cx + std::cos(st.angle) * st.dist * (maxDim * 0.55f);
        const float sy = cy + std::sin(st.angle) * st.dist * (minDim * 0.55f);
        const float a = std::clamp(st.dist * 0.9f, 0.0f, 0.70f);
        pushQuadV(m_body, sx - st.size, sy - st.size, sx + st.size, sy + st.size,
                  0.85f, 0.94f, 1.0f, a, 0.85f, 0.94f, 1.0f, a);
    }

    // 2. Center pulsing organic plasma core (violet top -> cyan rim)
    constexpr int kOrbSegs = 48;
    const float coreR = minDim * (0.075f + m_bassSmooth * 0.045f);
    for (int s = 0; s < kOrbSegs; ++s) {
        const float a0 = (static_cast<float>(s) / kOrbSegs) * kTwoPi;
        const float a1 = (static_cast<float>(s + 1) / kOrbSegs) * kTwoPi;
        const float wob0 = 1.0f + 0.08f * m_bassSmooth * std::sin(a0 * 7.0f + m_time * 4.5f);
        const float wob1 = 1.0f + 0.08f * m_bassSmooth * std::sin(a1 * 7.0f + m_time * 4.5f);
        const float x0 = cx + std::cos(a0) * coreR * wob0;
        const float y0 = cy + std::sin(a0) * coreR * wob0;
        const float x1 = cx + std::cos(a1) * coreR * wob1;
        const float y1 = cy + std::sin(a1) * coreR * wob1;

        // Filled fan triangle (center violet -> outer cyan-violet)
        const float rimMix0 = 0.5f + 0.5f * std::sin(a0); // bottom cyan, top purple
        const float rimMix1 = 0.5f + 0.5f * std::sin(a1);
        m_body.push_back({cx, cy, 0.38f, 0.22f, 0.90f, 0.95f});
        m_body.push_back({x0, y0, 0.45f * (1.0f - rimMix0), 0.30f + 0.65f * rimMix0, 0.96f, 0.95f});
        m_body.push_back({x1, y1, 0.45f * (1.0f - rimMix1), 0.30f + 0.65f * rimMix1, 0.96f, 0.95f});

        // Glowing rim aura
        pushSegment(m_glow, x0, y0, x1, y1, 6.0f + m_bassSmooth * 6.0f,
                    0.18f, 0.85f, 1.0f, 0.32f, 0.18f, 0.85f, 1.0f, 0.32f);
    }

    // 3. Outer radial capsule ring (turquoise top -> lavender/magenta sides -> white-hot bottom)
    const int spokes = std::clamp(count * 2, 48, 84);
    const float ringR = minDim * (0.28f + m_bassSmooth * 0.025f);
    const float maxBarLen = minDim * 0.14f;
    const float halfW = std::max(2.0f, (kTwoPi * ringR / static_cast<float>(spokes)) * 0.26f);

    for (int s = 0; s < spokes; ++s) {
        const float frac = static_cast<float>(s) / static_cast<float>(spokes);
        const float ang = -kPi * 0.5f + frac * kTwoPi; // 0 at top
        const float ca = std::cos(ang);
        const float sa = std::sin(ang);
        const float lvl = sampleMirroredBand(m_smooth, count, frac);
        const float len = minDim * 0.032f + lvl * maxBarLen;

        // Vertical position factor: 0 = top (cyan), 0.5 = sides (magenta/violet), 1 = bottom (white-pink)
        const float vf = 0.5f + 0.5f * sa;
        float r, g, b;
        if (vf < 0.5f) {
            const float t = vf * 2.0f;
            r = 0.10f + t * 0.72f;
            g = 0.92f - t * 0.58f;
            b = 0.95f + t * 0.05f;
        } else {
            const float t = (vf - 0.5f) * 2.0f;
            r = 0.82f + t * 0.18f;
            g = 0.34f + t * 0.64f;
            b = 1.00f;
        }

        pushRadialBar(m_glow, cx, cy, ca, sa, ringR - 2.0f, ringR + len + 4.0f, halfW * 1.9f,
                      r, g, b, 0.22f, r, g, b, 0.08f);
        pushRadialBar(m_body, cx, cy, ca, sa, ringR, ringR + len, halfW,
                      r, g, b, 0.96f,
                      std::min(1.0f, r + 0.15f), std::min(1.0f, g + 0.15f), std::min(1.0f, b + 0.15f), 0.98f);
    }

    // 4. Flowing luminous audio wave ribbon near bottom (signature detail of kick-pump.jpg)
    constexpr int kWavePts = 96;
    const float waveYBase = cy + ringR + minDim * 0.05f;
    const float waveLeft = cx - minDim * 0.52f;
    const float waveW = minDim * 1.04f;
    float wxPrev = 0.0f, wyPrev = 0.0f;
    for (int i = 0; i <= kWavePts; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kWavePts);
        const float env = std::sin(t * kPi); // smooth taper at ends
        const float band = sampleMirroredBand(m_smooth, count, t);
        const float wx = waveLeft + t * waveW;
        const float wy = waveYBase + env * (std::sin(t * 24.0f - m_time * 7.0f) * (10.0f + band * 34.0f) +
                                            std::cos(t * 11.0f + m_time * 4.5f) * (4.0f + m_bassSmooth * 18.0f));
        if (i > 0) {
            pushSegment(m_glow, wxPrev, wyPrev, wx, wy, 5.5f,
                        0.85f, 0.65f, 1.0f, 0.30f * env, 0.85f, 0.65f, 1.0f, 0.30f * env);
            pushSegment(m_body, wxPrev, wyPrev, wx, wy, 1.8f,
                        0.98f, 0.96f, 1.0f, 0.95f * env, 0.98f, 0.96f, 1.0f, 0.95f * env);
        }
        wxPrev = wx; wyPrev = wy;
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

// ============================================================
// 19. StyleShockwaveRings (Expanding Audio Ripples — Prewiev Kick&Bass.jpg)
// ============================================================

bool StyleShockwaveRings::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 12000;
    m_glow.reserve(kMaxV);
    m_body.reserve(kMaxV);
    m_smooth.fill(0.0f);
    for (auto& r : m_rings) r.active = false;
    m_activeRings = 0;
    m_prevBass = 0.0f;
    m_spawnCooldown = 0.0f;
    m_time = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleShockwaveRings::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleShockwaveRings::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearPureBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.68f, 0.16f);

    const float cx = frame.width * 0.5f;
    const float cy = frame.height * 0.5f;
    const float halfDiag = 0.52f * std::sqrt(frame.width * frame.width + frame.height * frame.height);
    const float minDim = std::min(frame.width, frame.height);
    const float bass = averageBass(m_smooth, count);
    m_time += frame.dtSeconds;
    m_spawnCooldown = std::max(0.0f, m_spawnCooldown - frame.dtSeconds);

    // Spawn a new shockwave ring on kick/bass pulse (or steadily while music plays)
    const bool kickHit = (bass > 0.42f && bass > m_prevBass + 0.05f) || (bass > 0.25f && m_spawnCooldown <= 0.0f);
    if (kickHit && m_spawnCooldown <= 0.0f) {
        for (auto& rw : m_rings) {
            if (rw.active) continue;
            rw.radius = 0.12f;
            rw.energy = std::clamp(bass, 0.30f, 1.0f);
            rw.phase = m_time * 3.0f;
            rw.wobbleFreq = 6.0f + std::fmod(m_time * 5.0f, 7.0f);
            rw.active = true;
            m_spawnCooldown = 0.26f;
            break;
        }
    }
    m_prevBass = bass;

    // Advance expanding rings
    m_activeRings = 0;
    for (auto& rw : m_rings) {
        if (!rw.active) continue;
        rw.radius += frame.dtSeconds * (0.42f + rw.energy * 0.32f);
        if (rw.radius > 1.25f) {
            rw.active = false;
        } else {
            ++m_activeRings;
        }
    }

    m_glow.clear();
    m_body.clear();

    // 1. Expanding undulating golden -> mint-cyan shockwave rings
    constexpr int kSegs = 96;
    for (const auto& rw : m_rings) {
        if (!rw.active) continue;
        const float lifeFrac = std::clamp((rw.radius - 0.12f) / 1.13f, 0.0f, 1.0f);
        const float alpha = (1.0f - lifeFrac) * (1.0f - lifeFrac * 0.4f);

        // Inner rings blazing gold/amber -> outer rings electric cyan/mint (like Prewiev Kick&Bass.jpg)
        const float r = 1.00f * (1.0f - lifeFrac) + 0.05f * lifeFrac;
        const float g = 0.72f * (1.0f - lifeFrac) + 0.96f * lifeFrac;
        const float b = 0.22f * (1.0f - lifeFrac) + 0.80f * lifeFrac;

        const float basePixR = rw.radius * halfDiag;
        const float thick = (1.0f - lifeFrac * 0.55f) * (3.5f + rw.energy * 5.0f);

        float px = 0.0f, py = 0.0f;
        for (int s = 0; s <= kSegs; ++s) {
            const float f = static_cast<float>(s % kSegs) / static_cast<float>(kSegs);
            const float ang = f * kTwoPi;
            const float band = sampleMirroredBand(m_smooth, count, f);
            const float undul = std::sin(ang * rw.wobbleFreq + rw.phase) * (8.0f + band * 26.0f * (1.0f - lifeFrac * 0.4f)) +
                                std::cos(ang * 13.0f - m_time * 4.0f) * (3.0f + band * 12.0f);
            const float rad = basePixR + undul;
            const float x = cx + std::cos(ang) * rad;
            const float y = cy + std::sin(ang) * rad;

            if (s > 0) {
                pushSegment(m_glow, px, py, x, y, thick * 2.8f, r, g, b, alpha * 0.26f, r, g, b, alpha * 0.26f);
                pushSegment(m_body, px, py, x, y, thick,
                            std::min(1.0f, r + 0.22f), std::min(1.0f, g + 0.22f), std::min(1.0f, b + 0.18f), alpha * 0.96f,
                            std::min(1.0f, r + 0.22f), std::min(1.0f, g + 0.22f), std::min(1.0f, b + 0.18f), alpha * 0.96f);
            }
            px = x; py = y;
        }
    }

    // 2. Pulsing center bass hub ring
    const float hubR = minDim * (0.10f + bass * 0.035f);
    float hxPrev = 0.0f, hyPrev = 0.0f;
    for (int s = 0; s <= 64; ++s) {
        const float ang = (static_cast<float>(s % 64) / 64.0f) * kTwoPi;
        const float hx = cx + std::cos(ang) * hubR;
        const float hy = cy + std::sin(ang) * hubR;
        if (s > 0) {
            pushSegment(m_glow, hxPrev, hyPrev, hx, hy, 8.0f + bass * 8.0f,
                        1.0f, 0.55f, 0.15f, 0.35f, 1.0f, 0.55f, 0.15f, 0.35f);
            pushSegment(m_body, hxPrev, hyPrev, hx, hy, 2.5f,
                        1.0f, 0.92f, 0.72f, 0.98f, 1.0f, 0.92f, 0.72f, 0.98f);
        }
        hxPrev = hx; hyPrev = hy;
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

// ============================================================
// 20. StyleSpectralMandala (Nested Harmonic Spectral Mandala)
// ============================================================

bool StyleSpectralMandala::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 18000;
    m_glow.reserve(kMaxV);
    m_body.reserve(kMaxV);
    m_smooth.fill(0.0f);
    m_time = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleSpectralMandala::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleSpectralMandala::render(QOpenGLFunctions_3_3_Core& gl, const ShaderProgram& shader, const RenderFrame& frame) {
    clearPureBlack(gl, frame.bgOpacity);
    const int count = std::clamp(frame.barCount, 1, kMaxBars);
    const float* src = frame.targets ? frame.targets : frame.levels;
    // Ultra-silky harmonic flow
    smoothLevels(src, m_smooth, count, frame.dtSeconds, 0.42f, 0.10f);

    const float cx = frame.width * 0.5f;
    const float cy = frame.height * 0.5f;
    const float maxR = std::min(frame.width, frame.height) * 0.44f;
    const float bass = averageBass(m_smooth, count);
    m_time += frame.dtSeconds;

    m_glow.clear();
    m_body.clear();

    // 1. Delicate spectral radial filaments (from center core outward like silk threads)
    const int rays = std::clamp(count * 3, 48, 96);
    for (int i = 0; i < rays; ++i) {
        const float frac = static_cast<float>(i) / static_cast<float>(rays);
        const float ang = frac * kTwoPi + m_time * 0.08f;
        const float band = sampleMirroredBand(m_smooth, count, frac);
        const float len = maxR * (0.45f + band * 0.52f);

        float r, g, b;
        // Full spectral wheel: deep bass red/orange -> teal -> royal blue -> violet
        hsvToRgb(frac + m_time * 0.02f, 0.85f, 1.0f, r, g, b);

        pushSegment(m_glow, cx, cy, cx + std::cos(ang) * len, cy + std::sin(ang) * len,
                    1.1f, 0.95f, 0.96f, 1.0f, 0.16f, r, g, b, 0.05f);
    }

    // 2. 10 Nested counter-rotating harmonic mandala layers
    constexpr int kLayers = 10;
    constexpr int kSegs = 96;
    for (int layer = 0; layer < kLayers; ++layer) {
        const float lf = static_cast<float>(layer + 1) / static_cast<float>(kLayers);
        const float layerR = maxR * (0.14f + lf * 0.82f);
        const float dir = (layer % 2 == 0) ? 1.0f : -1.0f;
        const float rot = m_time * (0.14f + (1.0f - lf) * 0.18f) * dir;
        const float petalFreq = 3.0f + static_cast<float>(layer % 5) * 2.0f;
        const int bandIdx = std::clamp((layer * count) / kLayers, 0, count - 1);
        const float layerEnergy = m_smooth[bandIdx];

        float px = 0.0f, py = 0.0f;
        float pr = 1.0f, pg = 1.0f, pb = 1.0f;
        const float lineAlpha = 0.24f + (1.0f - lf) * 0.28f + layerEnergy * 0.22f;

        for (int s = 0; s <= kSegs; ++s) {
            const float f = static_cast<float>(s % kSegs) / static_cast<float>(kSegs);
            const float ang = f * kTwoPi + rot;
            const float localBand = sampleMirroredBand(m_smooth, count, f);
            const float wave = std::sin(f * kTwoPi * petalFreq + m_time * 1.4f * dir) * (layerR * 0.08f * (0.4f + layerEnergy)) +
                               std::cos(f * kTwoPi * (petalFreq + 3.0f) - m_time * 1.1f) * (layerR * 0.045f * (0.3f + localBand));
            const float rad = layerR * (0.90f + 0.18f * layerEnergy) + wave;
            const float x = cx + std::cos(ang) * rad;
            const float y = cy + std::sin(ang) * rad;

            float r, g, b;
            hsvToRgb(f + lf * 0.12f + m_time * 0.02f, 0.78f - (1.0f - lf) * 0.35f, 1.0f, r, g, b);

            if (s > 0) {
                pushSegment(m_glow, px, py, x, y, 2.8f + (1.0f - lf) * 1.6f,
                            pr, pg, pb, lineAlpha * 0.42f, r, g, b, lineAlpha * 0.42f);
                pushSegment(m_body, px, py, x, y, 1.05f,
                            std::min(1.0f, pr + 0.20f), std::min(1.0f, pg + 0.20f), std::min(1.0f, pb + 0.20f), lineAlpha * 0.85f,
                            std::min(1.0f, r + 0.20f), std::min(1.0f, g + 0.20f), std::min(1.0f, b + 0.20f), lineAlpha * 0.85f);
            }
            px = x; py = y; pr = r; pg = g; pb = b;
        }
    }

    // 3. Luminous pearl center hub
    const float hubR = maxR * (0.045f + bass * 0.020f);
    for (int s = 0; s < 24; ++s) {
        const float a0 = (static_cast<float>(s) / 24.0f) * kTwoPi;
        const float a1 = (static_cast<float>(s + 1) / 24.0f) * kTwoPi;
        m_body.push_back({cx, cy, 1.0f, 1.0f, 1.0f, 0.98f});
        m_body.push_back({cx + std::cos(a0) * hubR, cy + std::sin(a0) * hubR, 0.85f, 0.92f, 1.0f, 0.88f});
        m_body.push_back({cx + std::cos(a1) * hubR, cy + std::sin(a1) * hubR, 0.85f, 0.92f, 1.0f, 0.88f});
    }

    shader.bind(gl, frame.width, frame.height);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_body, false);
    shader.unbind(gl);
}

} // namespace beyco
