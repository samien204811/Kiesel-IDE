#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include <GLFW/glfw3.h>

#ifdef __APPLE__
void setMacDockIconRGBA(const uint8_t *rgba, int width, int height);
#endif

struct GeneratedIcon {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> pixels; // RGBA8 (4 bytes per pixel)
};

enum class IconTheme { Paper, Obsidian };

namespace detail {
    struct Vec2 {
        float x = 0.0f;
        float y = 0.0f;
    };

    struct Rgb {
        float r = 0.0f;
        float g = 0.0f;
        float b = 0.0f;
    };

    struct Palette {
        Rgb badgeTop;
        Rgb badgeMid;
        Rgb badgeBottom;
        Rgb rimOuter;
        Rgb rimInner;
        Rgb inkA;
        Rgb inkB;
        Rgb accent;
        Rgb shadow;
        Rgb highlight;
    };

    inline Palette makePalette(IconTheme theme) {
        if (theme == IconTheme::Obsidian) {
            return {
                {0.155f, 0.145f, 0.165f}, // badgeTop
                {0.105f, 0.098f, 0.115f}, // badgeMid
                {0.058f, 0.054f, 0.064f}, // badgeBottom
                {0.46f, 0.39f, 0.56f}, // rimOuter
                {0.96f, 0.58f, 0.24f}, // rimInner
                {0.96f, 0.92f, 0.86f}, // inkA
                {0.34f, 0.78f, 0.98f}, // inkB
                {0.98f, 0.44f, 0.22f}, // accent (spiced ember)
                {0.0f, 0.0f, 0.0f}, // shadow
                {1.0f, 0.93f, 0.82f} // highlight
            };
        }
        return {
            {0.985f, 0.965f, 0.928f}, // badgeTop
            {0.942f, 0.906f, 0.854f}, // badgeMid
            {0.872f, 0.818f, 0.758f}, // badgeBottom
            {0.62f, 0.48f, 0.36f}, // rimOuter
            {0.95f, 0.56f, 0.22f}, // rimInner
            {0.13f, 0.12f, 0.15f}, // inkA
            {0.14f, 0.46f, 0.78f}, // inkB
            {0.92f, 0.36f, 0.14f}, // accent (vermilion spice)
            {0.24f, 0.15f, 0.10f}, // shadow
            {1.0f, 0.96f, 0.88f} // highlight
        };
    }

    inline float clamp01(float v) {
        return std::clamp(v, 0.0f, 1.0f);
    }

    inline float lerp(float a, float b, float t) {
        return a + (b - a) * t;
    }

    inline float smoothstep(float e0, float e1, float x) {
        const float t = clamp01((x - e0) / (e1 - e0));
        return t * t * (3.0f - 2.0f * t);
    }

    inline Rgb mix(const Rgb &a, const Rgb &b, float t) {
        return {lerp(a.r, b.r, t), lerp(a.g, b.g, t), lerp(a.b, b.b, t)};
    }

    inline Rgb shade(const Rgb &c, float tone) {
        return tone >= 0.0f ? mix(c, {1.0f, 1.0f, 1.0f}, tone) : mix(c, {0.0f, 0.0f, 0.0f}, -tone);
    }

    inline float hash2(int x, int y) {
        uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        return static_cast<float>(h & 0xFFFFFFu) / 16777215.0f;
    }

    inline float sdRoundedBox(float px, float py, float bx, float by, float r) {
        const float qx = std::abs(px) - bx + r;
        const float qy = std::abs(py) - by + r;
        const float ox = std::max(qx, 0.0f);
        const float oy = std::max(qy, 0.0f);
        return std::hypot(ox, oy) + std::min(std::max(qx, qy), 0.0f) - r;
    }

    // Lemniscate split into two open strands crossing at (0, 0).
    inline std::vector<Vec2> buildStrand(int which, int samples, float halfSpan, float yScale) {
        std::vector<Vec2> pts(static_cast<size_t>(samples) + 1);

        for (int i = 0; i <= samples; ++i) {
            constexpr float kPi = 3.14159265358979323846f;
            const float t = kPi * static_cast<float>(which)
                            + kPi * static_cast<float>(i) / static_cast<float>(samples);
            const float s = std::sin(t);
            const float c = std::cos(t);
            const float denom = 1.0f + s * s;
            pts[static_cast<size_t>(i)] = {(halfSpan * c) / denom, yScale * (halfSpan * s * c) / denom};
        }
        return pts;
    }

    struct Hit {
        float dist = 1e30f;
        float x = 0.0f;
        float u = 0.0f;
        float ox = 0.0f;
        float oy = 0.0f;
    };

    inline Hit closestOnStrand(float px, float py, const std::vector<Vec2> &pts) {
        Hit best;
        float bestSq = 1e30f;
        const size_t segs = pts.size() - 1;

        for (size_t i = 0; i < segs; ++i) {
            const Vec2 &p0 = pts[i];
            const Vec2 &p1 = pts[i + 1];

            const float vx = p1.x - p0.x;
            const float vy = p1.y - p0.y;
            const float wx = px - p0.x;
            const float wy = py - p0.y;

            const float segLenSq = vx * vx + vy * vy;
            const float proj = (segLenSq > 1e-12f) ? clamp01((wx * vx + wy * vy) / segLenSq) : 0.0f;

            const float cx = p0.x + proj * vx;
            const float cy = p0.y + proj * vy;
            const float dx = px - cx;
            const float dy = py - cy;
            const float dSq = dx * dx + dy * dy;

            if (dSq < bestSq) {
                bestSq = dSq;
                best.x = cx;
                best.u = (static_cast<float>(i) + proj) / static_cast<float>(segs);
                best.ox = dx;
                best.oy = dy;
            }
        }

        best.dist = std::sqrt(bestSq);
        const float inv = best.dist > 1e-6f ? 1.0f / best.dist : 0.0f;
        best.ox *= inv;
        best.oy *= inv;
        return best;
    }

    inline float ribbonWidth(float x, float halfSpan, float wMin, float wMax) {
        return lerp(wMin, wMax, smoothstep(0.0f, 0.55f, std::abs(x) / halfSpan));
    }

    inline Rgb shadeRibbon(const Palette &pal,
                           const Hit &h,
                           float w,
                           int which,
                           float nx,
                           float ny,
                           float aa) {
        constexpr float kTwoPi = 6.28318530717958647692f;

        // Tri-stop chromatic flow: cobalt/ink -> vermilion ember -> warm gold at lobes.
        const float loopT = 0.5f * static_cast<float>(which) + 0.5f * h.u;
        const float wave = 0.5f + 0.5f * std::sin(kTwoPi * loopT - 0.55f);
        const float lobeMix = smoothstep(0.18f, 0.85f, std::abs(h.x) / 0.64f);

        Rgb base = mix(pal.inkB, pal.inkA, wave);
        base = mix(base, pal.accent, (1.0f - lobeMix) * 0.65f + (which == 0 ? 0.22f : 0.0f));

        // Faceted crystal bevels + crisp outer rim.
        const float f = clamp01(h.dist / w);
        const float soft = std::min(1.5f * aa / w, 0.22f) + 0.012f;
        const float facet1 = smoothstep(0.26f - soft, 0.26f + soft, f);
        const float facet2 = smoothstep(0.64f - soft, 0.64f + soft, f);
        const float fq = 0.48f * facet1 + 0.36f * facet2;

        const float nxv = h.ox * fq;
        const float nyv = h.oy * fq;
        const float nzv = std::sqrt(std::max(1.0f - fq * fq, 0.0f));

        constexpr float Lx = -0.4511f, Ly = -0.5514f, Lz = 0.7018f;
        constexpr float Hx = -0.2445f, Hy = -0.2989f, Hz = 0.9225f;

        const float lit = nxv * Lx + nyv * Ly + nzv * Lz;
        const float spec = std::pow(std::max(nxv * Hx + nyv * Hy + nzv * Hz, 0.0f), 26.0f);

        // Static diagonal specular catchlight across the upper-left quadrant.
        const float diag = clamp01(1.0f - std::abs((0.72f * nx + 0.69f * ny) + 0.22f) / 0.28f);
        const float edgeOutline = smoothstep(0.84f, 0.99f, f);

        Rgb c = shade(base, (lit - 0.62f) * 0.55f);
        c = shade(c, -edgeOutline * 0.22f);
        c = mix(c, pal.highlight, clamp01(spec * 0.58f + diag * 0.14f));
        return c;
    }
} // namespace detail

// Static, high-contrast badge icon (no animation or time-based sheen).
inline GeneratedIcon generateInfinityIcon(int size = 256,
                                          float /*phase*/  = 0.0f,
                                          IconTheme theme = IconTheme::Paper) {
    GeneratedIcon icon;
    if (size <= 0) {
        return icon;
    }

    icon.width = size;
    icon.height = size;
    icon.pixels.resize(static_cast<size_t>(size) * static_cast<size_t>(size) * 4, 0);

    constexpr int kSamples = 256;
    constexpr float kHalfSpan = 0.64f;
    constexpr float kYScale = 1.35f;

    const detail::Palette pal = detail::makePalette(theme);
    const std::vector<detail::Vec2> strandA = detail::buildStrand(0, kSamples, kHalfSpan, kYScale);
    const std::vector<detail::Vec2> strandB = detail::buildStrand(1, kSamples, kHalfSpan, kYScale);

    const float invSize = 1.0f / static_cast<float>(size);
    const float aa = 2.2f * invSize;

    for (int y = 0; y < size; ++y) {
        const float ny = (2.0f * (static_cast<float>(y) + 0.5f) * invSize) - 1.0f;

        for (int x = 0; x < size; ++x) {
            constexpr float kBadgeHalf = 0.90f;
            constexpr float kBadgeR = 0.30f;
            constexpr float kWMax = 0.082f;
            constexpr float kGap = 0.032f;
            constexpr float kWMin = 0.042f;
            const float nx = (2.0f * (static_cast<float>(x) + 0.5f) * invSize) - 1.0f;

            const float dBox = detail::sdRoundedBox(nx, ny, kBadgeHalf, kBadgeHalf, kBadgeR);
            const float badgeAlpha = detail::clamp01(0.5f - dBox / aa);
            if (badgeAlpha <= 0.0f) {
                continue;
            }

            // 1. Multi-stop badge surface + radial spice glow at the crossing.
            const float vT = detail::clamp01((ny + kBadgeHalf) / (2.0f * kBadgeHalf));
            detail::Rgb c = vT < 0.55f
                                ? detail::mix(pal.badgeTop, pal.badgeMid, vT / 0.55f)
                                : detail::mix(pal.badgeMid, pal.badgeBottom, (vT - 0.55f) / 0.45f);

            const float coreGlow = std::exp(-((nx * nx) * 7.5f + (ny * ny) * 11.0f));
            c = detail::mix(c, pal.accent, coreGlow * (theme == IconTheme::Obsidian ? 0.16f : 0.10f));

            const float grain = detail::hash2(x, y) - 0.5f;
            c.r += grain * 0.010f;
            c.g += grain * 0.010f;
            c.b += grain * 0.010f;

            // Dual-tone chamfered bezel.
            const float outerRim = detail::clamp01(1.0f - std::abs(dBox + 0.012f) / 0.013f);
            const float innerRim = detail::clamp01(1.0f - std::abs(dBox + 0.036f) / 0.011f);
            c = detail::mix(c, pal.rimOuter, outerRim * 0.72f);
            c = detail::mix(c, pal.rimInner, innerRim * 0.35f);

            // 2. Contact shadow beneath the ribbon.
            {
                const float sx = nx - 0.022f;
                const float sy = ny - 0.042f;
                const detail::Hit sa = detail::closestOnStrand(sx, sy, strandA);
                const detail::Hit sb = detail::closestOnStrand(sx, sy, strandB);
                const float dA = sa.dist - detail::ribbonWidth(sa.x, kHalfSpan, kWMin, kWMax);
                const float dB = sb.dist - detail::ribbonWidth(sb.x, kHalfSpan, kWMin, kWMax);
                const float dS = std::min(dA, dB);
                const float shadowAlpha = std::exp(-std::max(dS, 0.0f) * 14.0f) * 0.28f;
                c = detail::mix(c, pal.shadow, shadowAlpha);
            }
            const detail::Rgb underlay = c;

            // 3. Strand A (under).
            const detail::Hit ha = detail::closestOnStrand(nx, ny, strandA);
            const float wa = detail::ribbonWidth(ha.x, kHalfSpan, kWMin, kWMax);
            const float aAlpha = detail::clamp01(0.5f - (ha.dist - wa) / aa);
            if (aAlpha > 0.0f) {
                c = detail::mix(c, detail::shadeRibbon(pal, ha, wa, 0, nx, ny, aa), aAlpha);
            }

            // 4. Crossing clearance halo + Strand B (over).
            const detail::Hit hb = detail::closestOnStrand(nx, ny, strandB);
            const float wb = detail::ribbonWidth(hb.x, kHalfSpan, kWMin, kWMax);
            const float dB = hb.dist - wb;

            const float gapMask = 1.0f - detail::smoothstep(0.12f, 0.34f, std::abs(hb.x) / kHalfSpan);
            const float gapAlpha = detail::clamp01(0.5f - (dB - kGap) / aa) * gapMask;
            c = detail::mix(c, underlay, gapAlpha);

            const float bAlpha = detail::clamp01(0.5f - dB / aa);
            if (bAlpha > 0.0f) {
                c = detail::mix(c, detail::shadeRibbon(pal, hb, wb, 1, nx, ny, aa), bAlpha);
            }

            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(size)
                                + static_cast<size_t>(x))
                               * 4;
            icon.pixels[idx + 0] = static_cast<uint8_t>(detail::clamp01(c.r) * 255.0f);
            icon.pixels[idx + 1] = static_cast<uint8_t>(detail::clamp01(c.g) * 255.0f);
            icon.pixels[idx + 2] = static_cast<uint8_t>(detail::clamp01(c.b) * 255.0f);
            icon.pixels[idx + 3] = static_cast<uint8_t>(badgeAlpha * 255.0f);
        }
    }

    return icon;
}

inline void applyAppIcon(GLFWwindow *window, IconTheme theme = IconTheme::Paper) {
    if (!window) {
        return;
    }

    GeneratedIcon icons[3] = {
        generateInfinityIcon(256, 0.0f, theme),
        generateInfinityIcon(64, 0.0f, theme),
        generateInfinityIcon(32, 0.0f, theme),
    };

    GLFWimage images[3];
    for (int i = 0; i < 3; ++i) {
        images[i] = {icons[i].width, icons[i].height, icons[i].pixels.data()};
    }
    glfwSetWindowIcon(window, 3, images);

#ifdef __APPLE__
    setMacDockIconRGBA(icons[0].pixels.data(), icons[0].width, icons[0].height);
#endif
}
