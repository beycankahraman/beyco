// SPDX-License-Identifier: MIT
#include "styles/Style3DAndRetro.h"

#include <algorithm>
#include <cmath>

namespace beyco {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

void clearBlackBg(QOpenGLFunctions_3_3_Core& gl, float opacity) {
    const float bgA = std::clamp(opacity, 0.20f, 1.0f);
    gl.glClearColor(0.0f, 0.0f, 0.0f, bgA);
    gl.glClear(GL_COLOR_BUFFER_BIT);
}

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

float rand01(uint32_t& state) noexcept {
    uint32_t x = state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

float sampleSmooth(const std::array<float, IVisualizerStyle::kMaxBars>& levels, int count, float normPos) noexcept {
    const float t = std::clamp(normPos, 0.0f, 1.0f);
    const float fIdx = t * static_cast<float>(std::max(1, count - 1));
    const int i0 = std::clamp(static_cast<int>(fIdx), 0, count - 1);
    const int i1 = std::min(count - 1, i0 + 1);
    const float frac = fIdx - static_cast<float>(i0);
    return levels[i0] * (1.0f - frac) + levels[i1] * frac;
}

float sampleMirrored(const std::array<float, IVisualizerStyle::kMaxBars>& levels, int count, float normAngle) noexcept {
    const float t = normAngle - std::floor(normAngle);
    const float m = (t <= 0.5f) ? (t * 2.0f) : ((1.0f - t) * 2.0f);
    return sampleSmooth(levels, count, m);
}

float avgRange(const std::array<float, IVisualizerStyle::kMaxBars>& levels, int count, float fromFrac, float toFrac) noexcept {
    const int a = std::clamp(static_cast<int>(fromFrac * count), 0, std::max(0, count - 1));
    const int b = std::clamp(static_cast<int>(toFrac * count), a + 1, std::max(1, count));
    float s = 0.0f;
    for (int i = a; i < b; ++i) s += levels[i];
    return s / static_cast<float>(b - a);
}

// Push a filled convex quad from 4 arbitrary 2D points (v0, v1, v2, v3)
void pushQuad4(std::vector<GLVertex>& out,
               float x0, float y0, float x1, float y1,
               float x2, float y2, float x3, float y3,
               float r, float g, float b, float a) {
    const GLVertex v0{x0, y0, r, g, b, a};
    const GLVertex v1{x1, y1, r, g, b, a};
    const GLVertex v2{x2, y2, r, g, b, a};
    const GLVertex v3{x3, y3, r, g, b, a};
    out.push_back(v0); out.push_back(v1); out.push_back(v2);
    out.push_back(v0); out.push_back(v2); out.push_back(v3);
}

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

Vec3 rotY(Vec3 p, float a) noexcept {
    const float c = std::cos(a);
    const float s = std::sin(a);
    return {p.x * c + p.z * s, p.y, -p.x * s + p.z * c};
}

Vec3 rotX(Vec3 p, float a) noexcept {
    const float c = std::cos(a);
    const float s = std::sin(a);
    return {p.x, p.y * c - p.z * s, p.y * s + p.z * c};
}

Vec3 rotZ(Vec3 p, float a) noexcept {
    const float c = std::cos(a);
    const float s = std::sin(a);
    return {p.x * c - p.y * s, p.x * s + p.y * c, p.z};
}
} // namespace

// ============================================================
// 21. StyleWaveTerrain3D (Scrolling 3D Perspective Wireframe Terrain)
// ============================================================

bool StyleWaveTerrain3D::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 28000;
    m_glow.reserve(kMaxV);
    m_core.reserve(kMaxV);
    m_smooth.fill(0.0f);
    for (auto& row : m_history) row.fill(0.0f);
    uint32_t seed = 0x12345678u;
    for (auto& r : m_rain) {
        r.x = rand01(seed);
        r.y = rand01(seed);
        r.speed = 0.18f + 0.32f * rand01(seed);
        r.len = 0.035f + 0.065f * rand01(seed);
    }
    m_scrollAcc = 0.0f;
    m_time = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleWaveTerrain3D::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleWaveTerrain3D::render(QOpenGLFunctions_3_3_Core& gl,
                                const ShaderProgram& shader,
                                const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int n = std::clamp(frame.barCount, 8, kMaxBars);
    const float dt = std::clamp(frame.dtSeconds, 0.001f, 0.05f);
    smoothLevels(frame.targets ? frame.targets : frame.levels, m_smooth, n, dt, 0.42f, 0.14f);

    const float avg = avgRange(m_smooth, n, 0.0f, 1.0f);
    const float bass = avgRange(m_smooth, n, 0.0f, 0.22f);
    m_time += dt * (0.65f + avg * 1.4f);

    const int cols = std::clamp(n + 8, 16, kMaxCols);

    // Shift terrain rows backward at ~24 rows/sec so audio waves roll into 3D depth
    m_scrollAcc += dt * (18.0f + bass * 14.0f);
    if (m_scrollAcc >= 1.0f) {
        m_scrollAcc -= std::floor(m_scrollAcc);
        for (int r = kRows - 1; r >= 1; --r) {
            m_history[r] = m_history[r - 1];
        }
    }
    // Live front-row wave with subtle smooth spatial undulation
    for (int c = 0; c < cols; ++c) {
        const float u = static_cast<float>(c) / static_cast<float>(cols - 1);
        const float v = sampleSmooth(m_smooth, n, u);
        const float wave = 0.06f * std::sin(u * 10.0f + m_time * 2.1f) * (0.25f + avg);
        m_history[0][c] = std::clamp(v * 0.92f + wave, 0.0f, 1.0f);
    }

    m_glow.clear();
    m_core.clear();

    const float W = frame.width;
    const float H = frame.height;

    // Subtle neon rain streaks in background (inspired by VIAxy.jpg)
    for (auto& d : m_rain) {
        d.y += d.speed * dt * (0.45f + avg * 1.6f);
        if (d.y > 1.15f) d.y -= 1.25f;
        const float x1 = d.x * W;
        const float y1 = d.y * H;
        const float x2 = x1 + d.len * W * 0.14f;
        const float y2 = y1 - d.len * H;
        pushSegment(m_core, x1, y1, x2, y2, 0.85f,
                    0.18f, 0.35f, 0.95f, 0.14f + avg * 0.18f,
                    0.08f, 0.15f, 0.55f, 0.0f);
    }

    // Perspective projection of (cols x kRows) 3D mesh (negative pitch = elevated top-down camera)
    const float yaw = 0.28f * std::sin(m_time * 0.35f) - 0.18f;
    const float pitch = -0.54f;
    const float camZ = 3.25f;
    const float focal = std::min(W, H) * 1.18f;
    const float cx = W * 0.5f;
    const float cy = H * 0.54f;

    std::array<std::array<Vec2, kMaxCols>, kRows> proj{};
    std::array<std::array<float, kMaxCols>, kRows> depthFade{};

    for (int r = 0; r < kRows; ++r) {
        const float zn = static_cast<float>(r) / static_cast<float>(kRows - 1); // 0 = near, 1 = far
        const float worldZ = -1.35f + zn * 2.85f;
        for (int c = 0; c < cols; ++c) {
            const float xn = (static_cast<float>(c) / static_cast<float>(cols - 1)) * 2.0f - 1.0f;
            const float worldX = xn * 2.25f;
            const float h = m_history[r][c];
            // Soft arch envelope so edges taper gracefully
            const float env = 1.0f - 0.18f * xn * xn;
            const float worldY = -0.35f + h * 0.95f * env;

            Vec3 p{worldX, worldY, worldZ};
            p = rotY(p, yaw);
            p = rotX(p, pitch);
            const float pz = std::max(0.6f, p.z + camZ);
            const float invZ = focal / pz;
            proj[r][c] = {cx + p.x * invZ, cy - p.y * invZ};
            depthFade[r][c] = std::clamp(1.0f - zn * 0.68f, 0.15f, 1.0f);
        }
    }

    auto heightColor = [](float h, float xn, float& r, float& g, float& b) {
        // Deep violet/indigo valleys -> electric blue -> vivid cyan -> ice-white crests
        const float t = std::clamp(h * 1.12f, 0.0f, 1.0f);
        if (t < 0.35f) {
            const float k = t / 0.35f;
            r = 0.34f - 0.22f * k + 0.10f * std::abs(xn);
            g = 0.12f + 0.30f * k;
            b = 0.72f + 0.24f * k;
        } else if (t < 0.75f) {
            const float k = (t - 0.35f) / 0.40f;
            r = 0.12f * (1.0f - k);
            g = 0.42f + 0.50f * k;
            b = 0.96f + 0.04f * k;
        } else {
            const float k = (t - 0.75f) / 0.25f;
            r = 0.58f * k;
            g = 0.92f + 0.08f * k;
            b = 1.0f;
        }
    };

    // Draw back-to-front grid lines (horizontal frequency contours + longitudinal depth lines)
    for (int r = kRows - 1; r >= 0; --r) {
        for (int c = 0; c < cols; ++c) {
            const float xn0 = (static_cast<float>(c) / static_cast<float>(cols - 1)) * 2.0f - 1.0f;
            const float h0 = m_history[r][c];
            float r0, g0, b0;
            heightColor(h0, xn0, r0, g0, b0);
            const float f0 = depthFade[r][c];
            const float a0 = (0.30f + 0.68f * h0) * f0;

            if (c + 1 < cols) {
                const float xn1 = (static_cast<float>(c + 1) / static_cast<float>(cols - 1)) * 2.0f - 1.0f;
                const float h1 = m_history[r][c + 1];
                float r1, g1, b1;
                heightColor(h1, xn1, r1, g1, b1);
                const float f1 = depthFade[r][c + 1];
                const float a1 = (0.30f + 0.68f * h1) * f1;
                const float thick = 0.95f + 1.05f * std::max(h0, h1) * f0;
                pushSegment(m_core, proj[r][c].x, proj[r][c].y, proj[r][c + 1].x, proj[r][c + 1].y,
                            thick, r0, g0, b0, a0, r1, g1, b1, a1);
                if (std::max(h0, h1) > 0.42f) {
                    pushSegment(m_glow, proj[r][c].x, proj[r][c].y, proj[r][c + 1].x, proj[r][c + 1].y,
                                thick * 3.0f, r0, g0, b0, a0 * 0.22f, r1, g1, b1, a1 * 0.22f);
                }
            }
            if (r + 1 < kRows) {
                const float h2 = m_history[r + 1][c];
                float r2, g2, b2;
                heightColor(h2, xn0, r2, g2, b2);
                const float f2 = depthFade[r + 1][c];
                const float a2 = (0.24f + 0.56f * h2) * f2;
                const float thick = 0.80f + 0.70f * std::max(h0, h2) * f0;
                pushSegment(m_core, proj[r][c].x, proj[r][c].y, proj[r + 1][c].x, proj[r + 1][c].y,
                            thick, r0, g0, b0, a0 * 0.85f, r2, g2, b2, a2 * 0.85f);
            }
        }
    }

    shader.bind(gl, W, H);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_core, true);
    shader.unbind(gl);
}

// ============================================================
// 22. StyleRotatingBars3D (Winamp 3D Rotating Spectrum Cubes + Stereo Scopes)
// ============================================================

bool StyleRotatingBars3D::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 16000;
    m_solid.reserve(kMaxV);
    m_overlay.reserve(4000);
    m_order.reserve(kMaxCols * kDepth);
    m_smooth.fill(0.0f);
    m_smoothL.fill(0.0f);
    m_smoothR.fill(0.0f);
    for (auto& r : m_history) r.fill(0.0f);
    m_scrollAcc = 0.0f;
    m_angle = 0.55f;
    m_scopePhase = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleRotatingBars3D::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleRotatingBars3D::render(QOpenGLFunctions_3_3_Core& gl,
                                 const ShaderProgram& shader,
                                 const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int n = std::clamp(frame.barCount, 8, kMaxBars);
    const float dt = std::clamp(frame.dtSeconds, 0.001f, 0.05f);

    smoothLevels(frame.targets ? frame.targets : frame.levels, m_smooth, n, dt, 0.58f, 0.20f);
    smoothLevels(frame.leftTargets ? frame.leftTargets : m_smooth.data(), m_smoothL, n, dt, 0.86f, 0.36f);
    smoothLevels(frame.rightTargets ? frame.rightTargets : m_smooth.data(), m_smoothR, n, dt, 0.86f, 0.36f);

    const float avg = avgRange(m_smooth, n, 0.0f, 1.0f);
    const float bass = avgRange(m_smooth, n, 0.0f, 0.24f);
    m_angle += dt * (0.30f + avg * 0.45f);
    m_scopePhase += dt * (11.5f + avg * 18.0f + bass * 10.0f);

    const int cols = std::clamp(n, 8, kMaxCols);

    // Push spectrum history rows back through the 3D floor
    m_scrollAcc += dt * 16.0f;
    if (m_scrollAcc >= 1.0f) {
        m_scrollAcc -= std::floor(m_scrollAcc);
        for (int r = kDepth - 1; r >= 1; --r) {
            m_history[r] = m_history[r - 1];
        }
    }
    for (int c = 0; c < cols; ++c) {
        const float u = static_cast<float>(c) / static_cast<float>(std::max(1, cols - 1));
        m_history[0][c] = sampleSmooth(m_smooth, n, u);
    }

    const float W = frame.width;
    const float H = frame.height;
    const float cx = W * 0.5f;
    const float cy = H * 0.56f;
    const float pitch = -0.60f; // Elevated top-down diagonal view looking onto the 3D bars
    const float camZ = 4.55f;
    const float focal = std::min(W, H) * 1.55f;

    auto transformPt = [&](Vec3 p) -> Vec3 {
        p = rotY(p, m_angle);
        p = rotX(p, pitch);
        p.z += camZ;
        return p;
    };
    auto projectPt = [&](Vec3 p) -> Vec2 {
        const float inv = focal / std::max(0.5f, p.z);
        return {cx + p.x * inv, cy - p.y * inv};
    };

    const float spanX = 2.5f;
    const float spanZ = 2.0f;
    const float cellX = spanX / static_cast<float>(cols);
    const float cellZ = spanZ / static_cast<float>(kDepth);
    const float halfW = cellX * 0.34f;
    const float halfD = cellZ * 0.34f;

    // Build Painter's-algorithm depth sort order (far to near)
    m_order.clear();
    for (int r = 0; r < kDepth; ++r) {
        const float wz = -spanZ * 0.5f + (static_cast<float>(r) + 0.5f) * cellZ;
        for (int c = 0; c < cols; ++c) {
            const float wx = -spanX * 0.5f + (static_cast<float>(c) + 0.5f) * cellX;
            const Vec3 center = transformPt({wx, 0.0f, wz});
            m_order.push_back({center.z, c, r, m_history[r][c]});
        }
    }
    std::sort(m_order.begin(), m_order.end(), [](const BarDrawItem& a, const BarDrawItem& b) {
        return a.depth > b.depth;
    });

    m_solid.clear();
    m_overlay.clear();

    for (const auto& item : m_order) {
        const float wx = -spanX * 0.5f + (static_cast<float>(item.col) + 0.5f) * cellX;
        const float wz = -spanZ * 0.5f + (static_cast<float>(item.row) + 0.5f) * cellZ;
        const float h = 0.05f + item.height * 1.15f;

        // Classic Winamp 3D rainbow hue by frequency column (blue -> cyan -> green -> yellow -> red)
        const float u = static_cast<float>(item.col) / static_cast<float>(std::max(1, cols - 1));
        const float hue = 0.62f * (1.0f - u);
        float cr, cg, cb;
        hsvToRgb(hue, 0.92f, 0.58f + 0.42f * item.height, cr, cg, cb);

        const float y0 = -0.45f;
        const float y1 = y0 + h;

        // 8 transformed corners of the 3D prism
        Vec3 b0 = transformPt({wx - halfW, y0, wz - halfD});
        Vec3 b1 = transformPt({wx + halfW, y0, wz - halfD});
        Vec3 b2 = transformPt({wx + halfW, y0, wz + halfD});
        Vec3 b3 = transformPt({wx - halfW, y0, wz + halfD});
        Vec3 t0 = transformPt({wx - halfW, y1, wz - halfD});
        Vec3 t1 = transformPt({wx + halfW, y1, wz - halfD});
        Vec3 t2 = transformPt({wx + halfW, y1, wz + halfD});
        Vec3 t3 = transformPt({wx - halfW, y1, wz + halfD});

        Vec2 pb0 = projectPt(b0), pb1 = projectPt(b1), pb2 = projectPt(b2), pb3 = projectPt(b3);
        Vec2 pt0 = projectPt(t0), pt1 = projectPt(t1), pt2 = projectPt(t2), pt3 = projectPt(t3);

        // Emit front-facing side quads using 2D screen-space signed winding area
        auto emitFaceIfVisible = [&](Vec2 q0, Vec2 q1, Vec2 q2, Vec2 q3, float shade) {
            const float cross = (q1.x - q0.x) * (q2.y - q0.y) - (q1.y - q0.y) * (q2.x - q0.x);
            if (cross < 0.0f) {
                pushQuad4(m_solid, q0.x, q0.y, q1.x, q1.y, q2.x, q2.y, q3.x, q3.y,
                          cr * shade, cg * shade, cb * shade, 0.96f);
            }
        };

        // Side faces (shaded left/right/front/back for crisp 3D volume)
        emitFaceIfVisible(pb0, pb1, pt1, pt0, 0.76f);
        emitFaceIfVisible(pb1, pb2, pt2, pt1, 0.58f);
        emitFaceIfVisible(pb2, pb3, pt3, pt2, 0.72f);
        emitFaceIfVisible(pb3, pb0, pt0, pt3, 0.54f);

        // Top cap (always visible from elevated camera — brightest lit face)
        pushQuad4(m_solid, pt0.x, pt0.y, pt1.x, pt1.y, pt2.x, pt2.y, pt3.x, pt3.y,
                  std::min(1.0f, cr * 1.18f + 0.08f),
                  std::min(1.0f, cg * 1.18f + 0.08f),
                  std::min(1.0f, cb * 1.18f + 0.08f),
                  0.98f);
    }

    // Dual energetic floating stereo oscilloscope ribbons (fast, wide-swinging Winamp style!)
    const int scopePts = 72;
    const float marginX = W * 0.07f;
    const float scopeW = W - 2.0f * marginX;
    for (int ch = 0; ch < 2; ++ch) {
        const auto& lvl = (ch == 0) ? m_smoothL : m_smoothR;
        const float baseY = (ch == 0) ? (H * 0.22f) : (H * 0.78f);
        const float ampY = H * 0.145f;
        const float dir = (ch == 0) ? 1.0f : -1.0f;
        float prevX = 0.0f, prevY = 0.0f;
        for (int i = 0; i < scopePts; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(scopePts - 1);
            const float v = std::pow(sampleSmooth(lvl, n, u), 0.75f);
            // Multi-harmonic rapid oscilloscope wave with crisp high-frequency sparkle
            const float p1 = u * 22.0f + m_scopePhase * dir;
            const float p2 = u * 54.0f - m_scopePhase * 1.85f * dir;
            const float p3 = u * 96.0f + m_scopePhase * 2.75f * dir;
            const float osc = 0.52f * std::sin(p1) + 0.34f * std::cos(p2) + 0.24f * std::sin(p3);
            const float env = 0.30f + 0.70f * std::sin(u * kPi);
            const float x = marginX + u * scopeW;
            const float y = baseY + osc * (0.06f + v * 1.15f) * ampY * env;
            if (i > 0) {
                pushSegment(m_overlay, prevX, prevY, x, y, 3.0f,
                            0.65f, 0.88f, 1.0f, 0.30f + 0.25f * v,
                            0.65f, 0.88f, 1.0f, 0.30f + 0.25f * v);
                pushSegment(m_overlay, prevX, prevY, x, y, 1.15f,
                            0.96f, 0.99f, 1.0f, 0.94f,
                            0.96f, 0.99f, 1.0f, 0.94f);
            }
            prevX = x;
            prevY = y;
        }
    }

    shader.bind(gl, W, H);
    m_mesh.draw(gl, m_solid, false);
    m_mesh.draw(gl, m_overlay, true);
    shader.unbind(gl);
}

// ============================================================
// 23. StyleRadialDisc3D (Tilted 3D Rainbow Turntable Disc + Vertical Spikes)
// ============================================================

bool StyleRadialDisc3D::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 16000;
    m_glow.reserve(kMaxV);
    m_core.reserve(kMaxV);
    m_smooth.fill(0.0f);
    m_fast.fill(0.0f);
    m_time = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleRadialDisc3D::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleRadialDisc3D::render(QOpenGLFunctions_3_3_Core& gl,
                               const ShaderProgram& shader,
                               const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int n = std::clamp(frame.barCount, 8, kMaxBars);
    const float dt = std::clamp(frame.dtSeconds, 0.001f, 0.05f);
    const float* src = frame.targets ? frame.targets : frame.levels;

    smoothLevels(src, m_smooth, n, dt, 0.45f, 0.16f);
    smoothLevels(src, m_fast, n, dt, 0.78f, 0.28f);

    const float avg = avgRange(m_smooth, n, 0.0f, 1.0f);
    const float bass = avgRange(m_smooth, n, 0.0f, 0.22f);
    m_time += dt * (0.25f + avg * 0.55f);

    m_glow.clear();
    m_core.clear();

    const float W = frame.width;
    const float H = frame.height;
    const float cx = W * 0.5f;
    const float cy = H * 0.62f;
    const float tilt = -1.04f + 0.07f * std::sin(m_time * 0.6f); // Elevated top-down perspective disc tilt
    const float camZ = 3.25f;
    const float focal = std::min(W, H) * 1.48f;

    auto proj3D = [&](Vec3 p) -> Vec2 {
        p = rotY(p, m_time * 0.35f);
        p = rotX(p, tilt);
        const float pz = std::max(0.5f, p.z + camZ);
        const float inv = focal / pz;
        return {cx + p.x * inv, cy - p.y * inv};
    };

    const int spokes = std::clamp(n * 3, 54, 120);
    const float rHole = 0.28f;
    const float rSpike = 0.68f;
    const float rOuter = 1.48f;

    for (int i = 0; i < spokes; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(spokes);
        const float angle = u * kTwoPi;
        const float ca = std::cos(angle);
        const float sa = std::sin(angle);

        const float lvl = sampleMirrored(m_smooth, n, u);
        const float spikeLvl = sampleMirrored(m_fast, n, u);

        float r, g, b;
        hsvToRgb(u, 0.94f, 0.95f, r, g, b);

        // Flat radial disc ray from inner dark hole out to outer rim
        const Vec2 pIn = proj3D({ca * rHole, 0.0f, sa * rHole});
        const Vec2 pMid = proj3D({ca * rSpike, 0.0f, sa * rSpike});

        // Inner disc segment (glows brighter toward spike ring)
        pushSegment(m_core, pIn.x, pIn.y, pMid.x, pMid.y, 1.35f,
                    r * 0.55f, g * 0.55f, b * 0.55f, 0.62f,
                    r, g, b, 0.92f);

        // Outer radial spoke with subtle ripple
        const float ripple = 0.05f * lvl * std::sin(u * 18.0f + m_time * 4.0f);
        const Vec2 pOutWave = proj3D({ca * rOuter, ripple, sa * rOuter});
        pushSegment(m_core, pMid.x, pMid.y, pOutWave.x, pOutWave.y, 1.35f,
                    r, g, b, 0.88f, r * 0.85f, g * 0.85f, b * 0.85f, 0.42f);

        // Sharp vertical 3D spectral spike shooting upward from the mid ring!
        const float spikeH = 0.04f + std::pow(spikeLvl, 1.15f) * (0.95f + bass * 0.35f);
        const Vec2 pTop = proj3D({ca * rSpike, spikeH, sa * rSpike});

        pushSegment(m_glow, pMid.x, pMid.y, pTop.x, pTop.y, 4.5f,
                    r, g, b, 0.25f + spikeLvl * 0.25f,
                    r, g, b, 0.10f + spikeLvl * 0.28f);
        pushSegment(m_core, pMid.x, pMid.y, pTop.x, pTop.y, 1.65f,
                    r, g, b, 0.95f,
                    std::min(1.0f, r + 0.28f), std::min(1.0f, g + 0.28f), std::min(1.0f, b + 0.28f), 0.98f);

        // Subtle secondary outer echo spike
        if (lvl > 0.25f) {
            const float rEcho = 1.02f;
            const Vec2 pE0 = proj3D({ca * rEcho, 0.0f, sa * rEcho});
            const Vec2 pE1 = proj3D({ca * rEcho, lvl * 0.26f, sa * rEcho});
            pushSegment(m_core, pE0.x, pE0.y, pE1.x, pE1.y, 1.1f,
                        r, g, b, 0.65f, r, g, b, 0.25f);
        }
    }

    shader.bind(gl, W, H);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_core, true);
    shader.unbind(gl);
}

// ============================================================
// 24. StyleSpiralVortex3D (3D Logarithmic Wireframe Spiral Canyon)
// ============================================================

bool StyleSpiralVortex3D::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 24000;
    m_glow.reserve(kMaxV);
    m_core.reserve(kMaxV);
    m_smooth.fill(0.0f);
    m_ringPulse.fill(0.0f);
    m_time = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleSpiralVortex3D::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleSpiralVortex3D::render(QOpenGLFunctions_3_3_Core& gl,
                                 const ShaderProgram& shader,
                                 const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int n = std::clamp(frame.barCount, 8, kMaxBars);
    const float dt = std::clamp(frame.dtSeconds, 0.001f, 0.05f);
    smoothLevels(frame.targets ? frame.targets : frame.levels, m_smooth, n, dt, 0.45f, 0.14f);

    const float avg = avgRange(m_smooth, n, 0.0f, 1.0f);
    const float bass = avgRange(m_smooth, n, 0.0f, 0.25f);
    m_time += dt * (0.45f + avg * 1.15f);

    m_glow.clear();
    m_core.clear();

    const float W = frame.width;
    const float H = frame.height;
    const float cx = W * 0.5f;
    const float cy = H * 0.52f;
    const float camZ = 3.10f;
    const float pitch = -0.72f + 0.06f * std::sin(m_time * 0.4f); // Elevated top-down view into spiral canyon
    const float focal = std::min(W, H) * 1.38f;

    std::array<Vec2, kTotalPts> pts{};
    std::array<float, kTotalPts> amps{};
    std::array<float, kTotalPts> radialT{};

    for (int i = 0; i < kTotalPts; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kTotalPts - 1); // 0 = center, 1 = outer rim
        const float angle = t * static_cast<float>(kTurns) * kTwoPi - m_time * 1.35f;
        const float radius = 0.09f + std::pow(t, 1.15f) * 1.75f;

        // Frequency band mapped outward + circular ripple
        const float bandU = std::fmod(t * 1.6f + 0.12f * std::sin(angle), 1.0f);
        const float lvl = sampleSmooth(m_smooth, n, std::abs(bandU));
        const float ridge = 0.18f * std::sin(t * 28.0f - m_time * 4.2f) * (0.35f + bass);
        // Canyon shape: depressed center vortex rising into terraced glowing walls
        const float canyonY = -0.58f * (1.0f - t) + lvl * (0.42f + 0.48f * t) + ridge * t;

        Vec3 p{std::cos(angle) * radius, canyonY, std::sin(angle) * radius};
        p = rotX(p, pitch);
        const float pz = std::max(0.55f, p.z + camZ);
        const float inv = focal / pz;
        pts[i] = {cx + p.x * inv, cy - p.y * inv};
        amps[i] = lvl;
        radialT[i] = t;
    }

    auto vortexColor = [](float t, float amp, float& r, float& g, float& b) {
        // Deep violet-indigo center -> icy cyan-teal -> glowing emerald-mint crests (hero-poster.webp!)
        const float k = std::clamp(t * 0.65f + amp * 0.55f, 0.0f, 1.0f);
        r = 0.24f * (1.0f - k) + 0.52f * amp * amp;
        g = 0.30f + 0.64f * k;
        b = 0.72f + 0.24f * (1.0f - std::abs(k - 0.5f) * 2.0f);
    };

    for (int i = 0; i < kTotalPts; ++i) {
        float r0, g0, b0;
        vortexColor(radialT[i], amps[i], r0, g0, b0);
        const float a0 = 0.28f + 0.66f * amps[i];

        // 1) Main spiral ridge contour
        if (i + 1 < kTotalPts) {
            float r1, g1, b1;
            vortexColor(radialT[i + 1], amps[i + 1], r1, g1, b1);
            const float a1 = 0.28f + 0.66f * amps[i + 1];
            const float w = 0.95f + 1.15f * std::max(amps[i], amps[i + 1]);
            pushSegment(m_core, pts[i].x, pts[i].y, pts[i + 1].x, pts[i + 1].y,
                        w, r0, g0, b0, a0, r1, g1, b1, a1);
            if (amps[i] > 0.45f) {
                pushSegment(m_glow, pts[i].x, pts[i].y, pts[i + 1].x, pts[i + 1].y,
                            w * 3.0f, r0, g0, b0, a0 * 0.22f, r1, g1, b1, a1 * 0.22f);
            }
        }

        // 2) Radial & diagonal triangulated wireframe mesh struts connecting adjacent spiral turns!
        const int nextTurn = i + kSegsPerTurn;
        if (nextTurn < kTotalPts) {
            float r2, g2, b2;
            vortexColor(radialT[nextTurn], amps[nextTurn], r2, g2, b2);
            const float a2 = 0.18f + 0.46f * amps[nextTurn];
            pushSegment(m_core, pts[i].x, pts[i].y, pts[nextTurn].x, pts[nextTurn].y,
                        0.85f, r0, g0, b0, a0 * 0.68f, r2, g2, b2, a2 * 0.68f);

            // Cross-diagonal creates the signature crystalline triangulated wireframe mesh!
            if (nextTurn + 1 < kTotalPts && (i % 2 == 0)) {
                pushSegment(m_core, pts[i].x, pts[i].y, pts[nextTurn + 1].x, pts[nextTurn + 1].y,
                            0.70f, r0, g0, b0, a0 * 0.42f, r2, g2, b2, a2 * 0.42f);
            }
        }
    }

    shader.bind(gl, W, H);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_core, true);
    shader.unbind(gl);
}

// ============================================================
// 25. StyleNeonTunnel (3D Flying Dual-Color Neon Wireframe Tunnel + Starbursts)
// ============================================================

bool StyleNeonTunnel::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 20000;
    m_glow.reserve(kMaxV);
    m_core.reserve(kMaxV);
    m_smooth.fill(0.0f);
    for (auto& f : m_flashes) f.active = false;
    m_activeFlashes = 0;
    m_zOffset = 0.0f;
    m_twist = 0.0f;
    m_prevBass = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleNeonTunnel::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleNeonTunnel::render(QOpenGLFunctions_3_3_Core& gl,
                             const ShaderProgram& shader,
                             const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int n = std::clamp(frame.barCount, 8, kMaxBars);
    const float dt = std::clamp(frame.dtSeconds, 0.001f, 0.05f);
    smoothLevels(frame.targets ? frame.targets : frame.levels, m_smooth, n, dt, 0.55f, 0.16f);

    const float avg = avgRange(m_smooth, n, 0.0f, 1.0f);
    const float bass = avgRange(m_smooth, n, 0.0f, 0.22f);

    // Fly forward continuously through infinite tunnel
    const float speed = 1.4f + bass * 4.2f + avg * 2.2f;
    m_zOffset = std::fmod(m_zOffset + dt * speed, 1.0f);
    m_twist += dt * (0.28f + avg * 0.75f);

    // Spawn starburst flares on punchy bass transients
    if (bass > 0.42f && bass > m_prevBass + 0.04f) {
        for (auto& fl : m_flashes) {
            if (!fl.active) {
                fl.active = true;
                fl.angle = rand01(m_rng) * kTwoPi;
                fl.z = 11.5f;
                fl.life = 1.0f;
                fl.hue = (rand01(m_rng) > 0.5f) ? 0.96f : 0.57f; // crimson or cyan-blue star
                break;
            }
        }
    }
    m_prevBass = bass;

    m_glow.clear();
    m_core.clear();

    const float W = frame.width;
    const float H = frame.height;
    const float cx = W * 0.5f;
    const float cy = H * 0.5f;
    const float focal = std::min(W, H) * 0.88f;

    // 2 interleaved 3D wireframe tunnels (electric cyan-blue & hot crimson-magenta like maxresdefault.jpg!)
    constexpr int kRings = 16;
    constexpr int kSides = 12;

    std::array<std::array<Vec2, kSides>, kRings> prevPtsA{};
    std::array<std::array<Vec2, kSides>, kRings> prevPtsB{};

    for (int r = kRings - 1; r >= 0; --r) {
        const float z = std::max(0.45f, static_cast<float>(r) + (1.0f - m_zOffset) * 1.0f + 0.35f);
        const float depthT = std::clamp(1.0f - z / static_cast<float>(kRings + 1), 0.0f, 1.0f);
        const float ringTwist = m_twist + z * 0.065f;
        const float swayX = 0.22f * std::sin(m_twist * 0.8f + z * 0.28f) * (0.4f + bass);
        const float swayY = 0.16f * std::cos(m_twist * 0.65f + z * 0.24f) * (0.4f + bass);

        for (int s = 0; s < kSides; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(kSides);
            const float lvl = sampleMirrored(m_smooth, n, u);

            // Slightly squarish-octagonal tunnel cross section that breathes with audio
            const float angA = u * kTwoPi + ringTwist;
            const float sqA = 1.0f + 0.14f * std::cos(4.0f * (angA - ringTwist));
            const float radA = (1.18f + 0.34f * lvl) * sqA;
            const float inv = focal / z;
            prevPtsA[r][s] = {cx + (std::cos(angA) * radA + swayX) * inv,
                              cy + (std::sin(angA) * radA + swayY) * inv};

            const float angB = angA + (kPi / static_cast<float>(kSides)) * 0.55f;
            const float sqB = 1.0f + 0.14f * std::cos(4.0f * (angB - ringTwist * 1.15f));
            const float radB = (1.24f + 0.30f * lvl) * sqB;
            prevPtsB[r][s] = {cx + (std::cos(angB) * radB + swayX) * inv,
                              cy + (std::sin(angB) * radB + swayY) * inv};
        }

        const float alpha = std::pow(depthT, 1.25f) * (0.45f + 0.55f * avg);
        const float thick = 0.9f + depthT * 2.1f;

        // Draw polygon rings (A = electric blue/cyan, B = hot red/magenta)
        for (int s = 0; s < kSides; ++s) {
            const int sn = (s + 1) % kSides;
            const auto& a0 = prevPtsA[r][s];
            const auto& a1 = prevPtsA[r][sn];
            const auto& b0 = prevPtsB[r][s];
            const auto& b1 = prevPtsB[r][sn];

            // Blue-cyan ring (white-hot near the center horizon)
            const float wh = std::clamp((1.0f - depthT) * 0.7f, 0.0f, 0.7f);
            pushSegment(m_glow, a0.x, a0.y, a1.x, a1.y, thick * 3.2f,
                        0.15f + wh, 0.55f + wh * 0.4f, 1.0f, alpha * 0.25f,
                        0.15f + wh, 0.55f + wh * 0.4f, 1.0f, alpha * 0.25f);
            pushSegment(m_core, a0.x, a0.y, a1.x, a1.y, thick,
                        0.32f + wh * 0.6f, 0.75f + wh * 0.25f, 1.0f, alpha,
                        0.32f + wh * 0.6f, 0.75f + wh * 0.25f, 1.0f, alpha);

            // Hot red-magenta ring
            pushSegment(m_glow, b0.x, b0.y, b1.x, b1.y, thick * 3.0f,
                        1.0f, 0.16f + wh * 0.5f, 0.36f + wh * 0.4f, alpha * 0.22f,
                        1.0f, 0.16f + wh * 0.5f, 0.36f + wh * 0.4f, alpha * 0.22f);
            pushSegment(m_core, b0.x, b0.y, b1.x, b1.y, thick * 0.9f,
                        1.0f, 0.34f + wh * 0.5f, 0.52f + wh * 0.4f, alpha * 0.92f,
                        1.0f, 0.34f + wh * 0.5f, 0.52f + wh * 0.4f, alpha * 0.92f);

            // Longitudinal tunnel rails connecting ring r to ring r+1
            if (r + 1 < kRings) {
                const auto& an = prevPtsA[r + 1][s];
                const auto& bn = prevPtsB[r + 1][s];
                pushSegment(m_core, a0.x, a0.y, an.x, an.y, thick * 0.75f,
                            0.20f, 0.62f, 1.0f, alpha * 0.75f,
                            0.18f, 0.52f, 1.0f, alpha * 0.48f);
                pushSegment(m_core, b0.x, b0.y, bn.x, bn.y, thick * 0.70f,
                            1.0f, 0.22f, 0.40f, alpha * 0.68f,
                            1.0f, 0.18f, 0.34f, alpha * 0.42f);
            }
        }
    }

    // Starburst sparks flying along the tunnel walls
    m_activeFlashes = 0;
    for (auto& fl : m_flashes) {
        if (!fl.active) continue;
        fl.z -= dt * (speed * 2.2f);
        fl.life -= dt * 0.55f;
        if (fl.z <= 0.4f || fl.life <= 0.0f) {
            fl.active = false;
            continue;
        }
        ++m_activeFlashes;
        const float inv = focal / fl.z;
        const float sx = cx + std::cos(fl.angle) * 0.95f * inv;
        const float sy = cy + std::sin(fl.angle) * 0.95f * inv;
        const float sz = (12.0f + 26.0f * bass) / std::max(0.8f, fl.z * 0.45f);
        float sr, sg, sb;
        hsvToRgb(fl.hue, 0.85f, 1.0f, sr, sg, sb);
        for (int k = 0; k < 6; ++k) {
            const float a = static_cast<float>(k) * (kPi / 6.0f) + m_twist;
            const float dx = std::cos(a) * sz;
            const float dy = std::sin(a) * sz;
            pushSegment(m_glow, sx - dx, sy - dy, sx + dx, sy + dy, 3.6f,
                        sr, sg, sb, 0.35f * fl.life, sr, sg, sb, 0.35f * fl.life);
            pushSegment(m_core, sx - dx, sy - dy, sx + dx, sy + dy, 1.2f,
                        1.0f, 0.96f, 0.98f, 0.92f * fl.life, 1.0f, 0.96f, 0.98f, 0.92f * fl.life);
        }
    }

    shader.bind(gl, W, H);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_core, true);
    shader.unbind(gl);
}

// ============================================================
// 26. StyleHyperspaceLasers (3D Warp Starfield + Crossed Neon Laser Blades)
// ============================================================

bool StyleHyperspaceLasers::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 12000;
    m_glow.reserve(kMaxV);
    m_core.reserve(kMaxV);
    m_smooth.fill(0.0f);
    m_time = 0.0f;
    m_energy = 0.0f;

    for (std::size_t i = 0; i < m_streaks.size(); ++i) {
        auto& s = m_streaks[i];
        const float ang = rand01(m_rng) * kTwoPi;
        const float rad = 0.22f + rand01(m_rng) * 1.65f;
        s.x = std::cos(ang) * rad;
        s.y = std::sin(ang) * rad;
        s.z = 0.25f + rand01(m_rng) * 4.5f;
        s.prevZ = s.z + 0.12f;
        s.speed = 0.85f + rand01(m_rng) * 1.45f;
        s.band = static_cast<int>(i % kMaxBars);
        // Vibrant cyan / electric green / crimson / gold palette
        const float pick = rand01(m_rng);
        if (pick < 0.45f) s.hue = 0.52f + rand01(m_rng) * 0.08f;      // cyan
        else if (pick < 0.68f) s.hue = 0.02f + rand01(m_rng) * 0.07f; // crimson-orange
        else if (pick < 0.86f) s.hue = 0.30f + rand01(m_rng) * 0.08f; // neon green
        else s.hue = 0.13f + rand01(m_rng) * 0.05f;                   // gold
    }
    return m_mesh.init(gl, kMaxV);
}

void StyleHyperspaceLasers::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleHyperspaceLasers::render(QOpenGLFunctions_3_3_Core& gl,
                                   const ShaderProgram& shader,
                                   const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int n = std::clamp(frame.barCount, 8, kMaxBars);
    const float dt = std::clamp(frame.dtSeconds, 0.001f, 0.05f);
    smoothLevels(frame.targets ? frame.targets : frame.levels, m_smooth, n, dt, 0.62f, 0.16f);

    const float bass = avgRange(m_smooth, n, 0.0f, 0.22f);
    const float mids = avgRange(m_smooth, n, 0.25f, 0.65f);
    const float highs = avgRange(m_smooth, n, 0.65f, 1.0f);
    m_energy = avgRange(m_smooth, n, 0.0f, 1.0f);
    m_time += dt * (0.5f + m_energy * 1.5f);

    m_glow.clear();
    m_core.clear();

    const float W = frame.width;
    const float H = frame.height;
    const float cx = W * 0.5f;
    const float cy = H * 0.5f;
    const float focal = std::min(W, H) * 0.75f;

    // 1) 3D hyperspace warp star-streaks flying past camera
    const float warpMul = 0.65f + bass * 3.8f + m_energy * 2.2f;
    for (auto& s : m_streaks) {
        const float bLvl = m_smooth[s.band % n];
        s.prevZ = s.z;
        s.z -= dt * s.speed * warpMul * (0.65f + bLvl * 1.1f);
        if (s.z <= 0.14f) {
            const float ang = rand01(m_rng) * kTwoPi;
            const float rad = 0.18f + rand01(m_rng) * 1.55f;
            s.x = std::cos(ang) * rad;
            s.y = std::sin(ang) * rad;
            s.z = 3.8f + rand01(m_rng) * 1.4f;
            s.prevZ = s.z + 0.08f;
            continue;
        }
        // Stretch trail back along depth for cinematic warp-speed motion blur
        const float tailZ = std::min(5.2f, s.z + (0.28f + 0.48f * bass + 0.25f * bLvl) * s.speed);
        const float xHead = cx + (s.x / s.z) * focal;
        const float yHead = cy + (s.y / s.z) * focal;
        const float xTail = cx + (s.x / tailZ) * focal;
        const float yTail = cy + (s.y / tailZ) * focal;

        const float nearFade = std::clamp(1.0f - s.z / 4.8f, 0.0f, 1.0f);
        const float alpha = nearFade * (0.40f + 0.60f * std::max(m_energy, bLvl));
        float r, g, b;
        hsvToRgb(s.hue, 0.85f, 1.0f, r, g, b);
        const float thick = 1.0f + nearFade * (2.2f + bLvl * 2.5f);

        pushSegment(m_glow, xTail, yTail, xHead, yHead, thick * 3.0f,
                    r, g, b, 0.0f, r, g, b, alpha * 0.26f);
        pushSegment(m_core, xTail, yTail, xHead, yHead, thick,
                    r, g, b, 0.0f,
                    std::min(1.0f, r + 0.35f), std::min(1.0f, g + 0.35f), std::min(1.0f, b + 0.35f), alpha);
    }

    // 2) Dramatic crossed diagonal neon laser blades (inspired by tOCUrVY5S9HyAAc5Xv1BbAeA8hw.avif!)
    const float diag = std::hypot(W, H) * 0.56f;
    struct BladeSpec {
        float angle;
        float r, g, b;
        float energy;
    };
    const float sway = 0.10f * std::sin(m_time * 1.1f);
    const std::array<BladeSpec, 4> blades{{
        {-0.64f + sway, 0.38f, 1.0f, 0.28f, 0.45f * bass + 0.55f * mids},   // neon emerald-lime X blade
        { 0.64f - sway, 1.0f, 0.22f, 0.20f, 0.60f * bass + 0.40f * highs},  // fiery crimson-red X blade
        {-0.58f + sway * 1.4f, 0.15f, 0.88f, 1.0f, mids},                   // electric cyan accent
        { 0.58f - sway * 1.4f, 1.0f, 0.72f, 0.18f, highs},                  // warm gold accent
    }};

    for (std::size_t i = 0; i < blades.size(); ++i) {
        const auto& bl = blades[i];
        const float e = std::clamp(bl.energy, 0.0f, 1.0f);
        if (e < 0.03f) continue;
        const float len = diag * (0.35f + 0.68f * e);
        const float ca = std::cos(bl.angle);
        const float sa = std::sin(bl.angle);
        const float ox = (i >= 2) ? (-sa * 16.0f * e) : 0.0f;
        const float oy = (i >= 2) ? ( ca * 16.0f * e) : 0.0f;
        const float x1 = cx + ox - ca * len;
        const float y1 = cy + oy - sa * len;
        const float x2 = cx + ox + ca * len;
        const float y2 = cy + oy + sa * len;
        const float baseW = (i < 2) ? (4.0f + 16.0f * e) : (2.0f + 6.0f * e);

        // Soft wide outer plasma glow
        pushSegment(m_glow, cx + ox, cy + oy, x1, y1, baseW * 2.8f,
                    bl.r, bl.g, bl.b, 0.30f * e, bl.r, bl.g, bl.b, 0.0f);
        pushSegment(m_glow, cx + ox, cy + oy, x2, y2, baseW * 2.8f,
                    bl.r, bl.g, bl.b, 0.30f * e, bl.r, bl.g, bl.b, 0.0f);
        // Vivid mid blade
        pushSegment(m_core, cx + ox, cy + oy, x1, y1, baseW * 0.75f,
                    bl.r, bl.g, bl.b, 0.85f * e, bl.r, bl.g, bl.b, 0.05f);
        pushSegment(m_core, cx + ox, cy + oy, x2, y2, baseW * 0.75f,
                    bl.r, bl.g, bl.b, 0.85f * e, bl.r, bl.g, bl.b, 0.05f);
        // White-hot core beam
        pushSegment(m_core, cx + ox, cy + oy, x1, y1, baseW * 0.22f,
                    1.0f, 0.98f, 0.95f, 0.92f * e, 1.0f, 0.98f, 0.95f, 0.0f);
        pushSegment(m_core, cx + ox, cy + oy, x2, y2, baseW * 0.22f,
                    1.0f, 0.98f, 0.95f, 0.92f * e, 1.0f, 0.98f, 0.95f, 0.0f);
    }

    shader.bind(gl, W, H);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_core, true);
    shader.unbind(gl);
}

// ============================================================
// 27. StyleCyberCylinder3D (Tilted 3D Holographic Core Cylinder + Cyber Traces)
// ============================================================

bool StyleCyberCylinder3D::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 20000;
    m_glow.reserve(kMaxV);
    m_core.reserve(kMaxV);
    m_smooth.fill(0.0f);
    m_spin = 0.0f;
    m_time = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleCyberCylinder3D::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleCyberCylinder3D::render(QOpenGLFunctions_3_3_Core& gl,
                                  const ShaderProgram& shader,
                                  const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int n = std::clamp(frame.barCount, 8, kMaxBars);
    const float dt = std::clamp(frame.dtSeconds, 0.001f, 0.05f);
    smoothLevels(frame.targets ? frame.targets : frame.levels, m_smooth, n, dt, 0.52f, 0.16f);

    const float avg = avgRange(m_smooth, n, 0.0f, 1.0f);
    const float bass = avgRange(m_smooth, n, 0.0f, 0.24f);
    m_spin += dt * (0.45f + avg * 1.35f);
    m_time += dt;

    m_glow.clear();
    m_core.clear();

    const float W = frame.width;
    const float H = frame.height;
    const float cx = W * 0.5f;
    const float cy = H * 0.5f;
    const float camZ = 3.55f;
    const float focal = std::min(W, H) * 1.15f;

    // 1) Crisp 90-degree cyber circuit traces radiating behind the cylinder (istockphoto + lzJ2ZO2)
    constexpr int kTraces = 18;
    for (int i = 0; i < kTraces; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(kTraces);
        const float lvl = sampleSmooth(m_smooth, n, u);
        const float side = (i % 2 == 0) ? -1.0f : 1.0f;
        const float yFrac = 0.10f + 0.80f * (static_cast<float>(i / 2) / static_cast<float>(kTraces / 2));
        const float y0 = H * yFrac;
        const float xEdge = (side < 0.0f) ? 0.0f : W;
        const float xBend = cx + side * W * (0.18f + 0.14f * std::fmod(i * 0.37f, 1.0f));
        const float yEnd = y0 + (yFrac < 0.5f ? -H * 0.06f : H * 0.06f);
        const float xEnd = xBend - side * W * (0.04f + 0.06f * lvl);

        const bool isGreen = (i % 3 == 0);
        const float tr = isGreen ? 0.18f : (i % 3 == 1 ? 0.18f : 0.92f);
        const float tg = isGreen ? 0.95f : (i % 3 == 1 ? 0.55f : 0.20f);
        const float tb = isGreen ? 0.48f : (i % 3 == 1 ? 1.0f : 0.72f);
        const float a = 0.10f + 0.34f * lvl;

        pushSegment(m_core, xEdge, y0, xBend, y0, 1.0f, tr, tg, tb, a * 0.5f, tr, tg, tb, a);
        pushSegment(m_core, xBend, y0, xEnd, yEnd, 1.0f, tr, tg, tb, a, tr, tg, tb, a * 0.8f);
    }

    // 3D cylinder orientation (dramatic diagonal hologram tilt like lzJ2ZO2.jpg!)
    const float tiltZ = -0.34f + 0.06f * std::sin(m_time * 0.55f);
    const float tiltX = 0.42f + 0.08f * std::cos(m_time * 0.42f);

    auto projCyl = [&](Vec3 p) -> Vec2 {
        p = rotY(p, m_spin);
        p = rotX(p, tiltX);
        p = rotZ(p, tiltZ);
        const float pz = std::max(0.6f, p.z + camZ);
        const float inv = focal / pz;
        return {cx + p.x * inv, cy - p.y * inv};
    };

    const float cylR = 0.76f + 0.06f * bass;
    const float cylHalfH = 1.05f;
    constexpr int kStruts = 24;

    // 2) Top & bottom holographic end-cap rings + vertical rotating energy struts
    for (int i = 0; i < kStruts; ++i) {
        const float u0 = static_cast<float>(i) / static_cast<float>(kStruts);
        const float u1 = static_cast<float>((i + 1) % kStruts) / static_cast<float>(kStruts);
        const float a0 = u0 * kTwoPi;
        const float a1 = u1 * kTwoPi;
        const float lvl = sampleMirrored(m_smooth, n, u0);

        const Vec2 top0 = projCyl({std::cos(a0) * cylR,  cylHalfH, std::sin(a0) * cylR});
        const Vec2 top1 = projCyl({std::cos(a1) * cylR,  cylHalfH, std::sin(a1) * cylR});
        const Vec2 bot0 = projCyl({std::cos(a0) * cylR, -cylHalfH, std::sin(a0) * cylR});
        const Vec2 bot1 = projCyl({std::cos(a1) * cylR, -cylHalfH, std::sin(a1) * cylR});

        // End-cap wireframe rings (cool ice-blue)
        pushSegment(m_core, top0.x, top0.y, top1.x, top1.y, 1.5f,
                    0.58f, 0.78f, 0.98f, 0.62f, 0.58f, 0.78f, 0.98f, 0.62f);
        pushSegment(m_core, bot0.x, bot0.y, bot1.x, bot1.y, 1.5f,
                    0.58f, 0.78f, 0.98f, 0.62f, 0.58f, 0.78f, 0.98f, 0.62f);

        // Vertical glowing struts (alternating emerald green & electric blue)
        const bool emerald = (i % 4 == 0);
        const float sr = emerald ? 0.22f : 0.20f;
        const float sg = emerald ? 1.0f  : 0.42f;
        const float sb = emerald ? 0.58f : 1.0f;
        const float sa = (emerald ? 0.52f : 0.34f) + 0.45f * lvl;
        pushSegment(m_core, top0.x, top0.y, bot0.x, bot0.y, emerald ? 1.5f : 1.1f,
                    sr, sg, sb, sa * 0.75f, sr, sg, sb, sa * 0.75f);
        if (lvl > 0.35f) {
            pushSegment(m_glow, top0.x, top0.y, bot0.x, bot0.y, 3.8f,
                        sr, sg, sb, sa * 0.20f, sr, sg, sb, sa * 0.20f);
        }
    }

    // 3) 5 dense equatorial audio-reactive hologram spectrum rings around the cylinder waist!
    constexpr int kEqSegs = 64;
    struct RingDef {
        float yPos;
        float r, g, b;
        float bandShift;
        float boost;
    };
    const std::array<RingDef, 5> rings{{
        { 0.34f, 0.16f, 0.96f, 0.85f, 0.00f, 0.34f}, // cyan-mint upper band
        { 0.16f, 0.22f, 0.60f, 1.00f, 0.20f, 0.42f}, // electric blue
        { 0.00f, 1.00f, 0.18f, 0.68f, 0.40f, 0.52f}, // hot magenta equator core!
        {-0.16f, 0.36f, 0.42f, 1.00f, 0.60f, 0.42f}, // indigo-blue
        {-0.34f, 0.18f, 0.92f, 0.65f, 0.80f, 0.34f}, // emerald-cyan lower band
    }};

    for (const auto& rd : rings) {
        Vec2 prev{};
        for (int s = 0; s <= kEqSegs; ++s) {
            const float u = static_cast<float>(s % kEqSegs) / static_cast<float>(kEqSegs);
            const float a = u * kTwoPi;
            const float lvl = sampleMirrored(m_smooth, n, u + rd.bandShift);
            const float rad = cylR + 0.04f + lvl * rd.boost;
            const float yJitter = rd.yPos + 0.06f * lvl * std::sin(a * 8.0f + m_spin * 3.0f);
            const Vec2 cur = projCyl({std::cos(a) * rad, yJitter, std::sin(a) * rad});
            if (s > 0) {
                const float alpha = 0.42f + 0.56f * lvl;
                const float w = 1.25f + 1.4f * lvl;
                pushSegment(m_glow, prev.x, prev.y, cur.x, cur.y, w * 3.2f,
                            rd.r, rd.g, rd.b, alpha * 0.26f, rd.r, rd.g, rd.b, alpha * 0.26f);
                pushSegment(m_core, prev.x, prev.y, cur.x, cur.y, w,
                            rd.r, rd.g, rd.b, alpha, rd.r, rd.g, rd.b, alpha);
            }
            prev = cur;
        }
    }

    shader.bind(gl, W, H);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_core, true);
    shader.unbind(gl);
}

// ============================================================
// 28. StyleWinampRibbons (True Stereo Multi-Layer Glowing Oscilloscope Waves)
// ============================================================

bool StyleWinampRibbons::initialize(QOpenGLFunctions_3_3_Core& gl) {
    constexpr std::size_t kMaxV = 28000;
    m_glow.reserve(kMaxV);
    m_core.reserve(kMaxV);
    m_smoothL.fill(0.0f);
    m_smoothR.fill(0.0f);
    for (auto& frameArr : m_trailY) {
        for (auto& rib : frameArr) rib.fill(0.5f);
    }
    m_trailHead = 0;
    m_trailAcc = 0.0f;
    m_time = 0.0f;
    return m_mesh.init(gl, kMaxV);
}

void StyleWinampRibbons::release(QOpenGLFunctions_3_3_Core& gl) {
    m_mesh.release(gl);
}

void StyleWinampRibbons::render(QOpenGLFunctions_3_3_Core& gl,
                                const ShaderProgram& shader,
                                const RenderFrame& frame) {
    clearBlackBg(gl, frame.bgOpacity);
    const int n = std::clamp(frame.barCount, 8, kMaxBars);
    const float dt = std::clamp(frame.dtSeconds, 0.001f, 0.05f);

    const float* srcL = frame.leftTargets ? frame.leftTargets : (frame.targets ? frame.targets : frame.levels);
    const float* srcR = frame.rightTargets ? frame.rightTargets : (frame.targets ? frame.targets : frame.levels);
    smoothLevels(srcL, m_smoothL, n, dt, 0.62f, 0.18f);
    smoothLevels(srcR, m_smoothR, n, dt, 0.62f, 0.18f);

    const float avgL = avgRange(m_smoothL, n, 0.0f, 1.0f);
    const float avgR = avgRange(m_smoothR, n, 0.0f, 1.0f);
    m_time += dt * (1.2f + (avgL + avgR) * 1.4f);

    // Advance motion-trail ring buffer at ~30 Hz for classic silky Winamp AVS phosphor trails
    m_trailAcc += dt * 32.0f;
    if (m_trailAcc >= 1.0f) {
        m_trailAcc -= std::floor(m_trailAcc);
        m_trailHead = (m_trailHead + 1) % kTrails;
    }

    // 6 symmetric layered ribbons (inspired by imaddges.jpeg: hot pink outer -> orange -> gold -> green -> blue)
    struct RibbonStyle {
        float yAnchor;   // normalized vertical baseline
        float direction; // -1 upward / +1 downward
        float ampScale;
        float freqMul;
        float r, g, b;
        bool useRight;
    };
    const std::array<RibbonStyle, kRibbons> specs{{
        {0.15f, -1.0f, 0.24f, 16.0f, 1.00f, 0.08f, 0.46f, false}, // top hot magenta peaks (L)
        {0.26f, -1.0f, 0.16f, 11.0f, 1.00f, 0.56f, 0.12f, false}, // top warm orange-gold (L)
        {0.37f, -1.0f, 0.14f, 20.0f, 0.36f, 0.96f, 0.42f, false}, // top electric green-lime (L)
        {0.63f,  1.0f, 0.14f, 20.0f, 0.28f, 0.72f, 1.00f, true }, // bottom electric cyan-blue (R)
        {0.74f,  1.0f, 0.16f, 11.0f, 1.00f, 0.78f, 0.18f, true }, // bottom golden-amber (R)
        {0.85f,  1.0f, 0.24f, 16.0f, 1.00f, 0.10f, 0.44f, true }, // bottom hot crimson-pink peaks (R)
    }};

    // Compute live waveform positions for current trail slot
    for (int rib = 0; rib < kRibbons; ++rib) {
        const auto& sp = specs[rib];
        const auto& lvlArr = sp.useRight ? m_smoothR : m_smoothL;
        for (int i = 0; i < kPts; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(kPts - 1);
            const float v = sampleSmooth(lvlArr, n, u);
            // Multi-harmonic oscilloscope wiggle modulated by spectrum energy
            const float harmonic =
                0.55f * std::sin(u * sp.freqMul + m_time * (sp.useRight ? -2.6f : 2.6f) + rib * 1.1f) +
                0.35f * std::cos(u * sp.freqMul * 2.1f - m_time * 3.8f + rib) +
                0.35f * sp.direction;
            const float offset = harmonic * std::pow(v, 0.85f) * sp.ampScale;
            m_trailY[m_trailHead][rib][i] = std::clamp(sp.yAnchor + offset, 0.03f, 0.97f);
        }
    }

    m_glow.clear();
    m_core.clear();

    const float W = frame.width;
    const float H = frame.height;

    // Render trails oldest-to-newest for silky Winamp phosphor glow
    for (int age = kTrails - 1; age >= 0; --age) {
        const int slot = (m_trailHead - age + kTrails) % kTrails;
        const float ageFade = (age == 0) ? 1.0f : (0.50f / static_cast<float>(age + 1));

        for (int rib = 0; rib < kRibbons; ++rib) {
            const auto& sp = specs[rib];
            const auto& lvlArr = sp.useRight ? m_smoothR : m_smoothL;
            const float energy = sp.useRight ? avgR : avgL;
            const float baseThick = (rib == 0 || rib == 5) ? 2.6f : 1.85f;

            for (int i = 0; i < kPts - 1; ++i) {
                const float u0 = static_cast<float>(i) / static_cast<float>(kPts - 1);
                const float u1 = static_cast<float>(i + 1) / static_cast<float>(kPts - 1);
                const float x0 = u0 * W;
                const float x1 = u1 * W;
                const float y0 = m_trailY[slot][rib][i] * H;
                const float y1 = m_trailY[slot][rib][i + 1] * H;

                const float v = 0.5f * (sampleSmooth(lvlArr, n, u0) + sampleSmooth(lvlArr, n, u1));
                const float alpha = std::clamp((0.28f + 0.72f * std::max(v, energy)) * ageFade, 0.05f, 1.0f);
                const float thick = baseThick * (0.75f + 1.15f * v);

                // Wide neon bloom
                pushSegment(m_glow, x0, y0, x1, y1, thick * 3.8f,
                            sp.r, sp.g, sp.b, alpha * 0.24f,
                            sp.r, sp.g, sp.b, alpha * 0.24f);

                // Sharp luminous ribbon core (live frame gets hot white-tinted center)
                if (age == 0) {
                    pushSegment(m_core, x0, y0, x1, y1, thick,
                                sp.r, sp.g, sp.b, alpha,
                                sp.r, sp.g, sp.b, alpha);
                    pushSegment(m_core, x0, y0, x1, y1, thick * 0.36f,
                                std::min(1.0f, sp.r + 0.55f),
                                std::min(1.0f, sp.g + 0.55f),
                                std::min(1.0f, sp.b + 0.55f), alpha * 0.85f,
                                std::min(1.0f, sp.r + 0.55f),
                                std::min(1.0f, sp.g + 0.55f),
                                std::min(1.0f, sp.b + 0.55f), alpha * 0.85f);
                } else {
                    pushSegment(m_core, x0, y0, x1, y1, thick * 0.85f,
                                sp.r, sp.g, sp.b, alpha * 0.65f,
                                sp.r, sp.g, sp.b, alpha * 0.65f);
                }
            }
        }
    }

    shader.bind(gl, W, H);
    m_mesh.draw(gl, m_glow, true);
    m_mesh.draw(gl, m_core, true);
    shader.unbind(gl);
}

} // namespace beyco
