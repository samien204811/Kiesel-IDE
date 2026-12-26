#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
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
        Rgb caustic;
        Rgb shadow;
        Rgb highlight;
    };

    inline Palette makePalette(IconTheme theme) {
        if (theme == IconTheme::Obsidian) {
            return {
                {0.052f, 0.064f, 0.132f}, // badgeTop
                {0.028f, 0.036f, 0.086f}, // badgeMid
                {0.012f, 0.016f, 0.044f}, // badgeBottom
                {0.34f, 0.54f, 0.98f}, // rimOuter
                {0.58f, 0.96f, 1.00f}, // rimInner (ice-cyan bevel)
                {0.20f, 0.56f, 1.00f}, // inkA (electric cobalt)
                {0.10f, 0.95f, 0.88f}, // inkB (hyper cyan-mint)
                {0.76f, 0.34f, 1.00f}, // accent (neon violet)
                {0.62f, 0.92f, 1.00f}, // caustic (prismatic glint)
                {0.00f, 0.00f, 0.02f}, // shadow
                {0.96f, 0.99f, 1.00f} // highlight
            };
        }
        return {
            {0.945f, 0.968f, 1.000f}, // badgeTop
            {0.865f, 0.912f, 0.982f}, // badgeMid
            {0.760f, 0.830f, 0.945f}, // badgeBottom
            {0.26f, 0.50f, 0.94f}, // rimOuter
            {0.08f, 0.78f, 0.96f}, // rimInner
            {0.12f, 0.42f, 0.96f}, // inkA
            {0.04f, 0.76f, 0.82f}, // inkB
            {0.60f, 0.24f, 0.98f}, // accent
            {0.48f, 0.86f, 1.00f}, // caustic
            {0.05f, 0.10f, 0.26f}, // shadow
            {1.00f, 1.00f, 1.00f} // highlight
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

    inline Rgb screen(const Rgb &a, const Rgb &b, float amount) {
        const Rgb s{
            1.0f - (1.0f - a.r) * (1.0f - b.r),
            1.0f - (1.0f - a.g) * (1.0f - b.g),
            1.0f - (1.0f - a.b) * (1.0f - b.b)
        };
        return mix(a, s, clamp01(amount));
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

        // Iridescent ribbon flow: cobalt -> cyan-mint -> neon violet lobe accents.
        const float loopT = 0.5f * static_cast<float>(which) + 0.5f * h.u;
        const float wave = 0.5f + 0.5f * std::sin(kTwoPi * loopT - 0.65f);
        const float lobeSpan = smoothstep(0.16f, 0.82f, std::abs(h.x) / 0.64f);
        const float crossFocus = 1.0f - smoothstep(0.05f, 0.36f, std::abs(h.x) / 0.64f);

        Rgb base = mix(pal.inkA, pal.inkB, wave);
        base = mix(base, pal.accent, clamp01(lobeSpan * 0.45f + (which == 1 ? 0.22f : 0.06f)));
        base = screen(base, pal.caustic, crossFocus * 0.32f);

        // Stepped crystalline bevels + crisp outer rim.
        const float f = clamp01(h.dist / w);
        const float soft = std::min(1.5f * aa / w, 0.22f) + 0.012f;
        const float facet1 = smoothstep(0.24f - soft, 0.24f + soft, f);
        const float facet2 = smoothstep(0.60f - soft, 0.60f + soft, f);
        const float fq = 0.52f * facet1 + 0.38f * facet2;

        const float nxv = h.ox * fq;
        const float nyv = h.oy * fq;
        const float nzv = std::sqrt(std::max(1.0f - fq * fq, 0.0f));

        constexpr float Lx = -0.4511f, Ly = -0.5514f, Lz = 0.7018f;
        constexpr float Hx = -0.2445f, Hy = -0.2989f, Hz = 0.9225f;

        const float lit = nxv * Lx + nyv * Ly + nzv * Lz;
        const float spec = std::pow(std::max(nxv * Hx + nyv * Hy + nzv * Hz, 0.0f), 20.0f);

        // Prismatic diagonal catchlight + razor edge accent.
        const float diagBand = std::exp(-std::pow(((0.74f * nx + 0.67f * ny) + 0.16f) / 0.20f, 2.0f));
        const float edgeOutline = smoothstep(0.82f, 0.99f, f);
        const float coreSpine = 1.0f - smoothstep(0.0f, 0.22f, f);

        Rgb c = shade(base, (lit - 0.56f) * 0.68f);
        c = screen(c, pal.highlight, coreSpine * 0.26f);
        c = shade(c, -edgeOutline * 0.28f);
        c = screen(c, pal.highlight, clamp01(spec * 0.74f + diagBand * 0.28f));
        return c;
    }
} // namespace detail

inline GeneratedIcon generateInfinityIcon(int size = 256,
                                          float /*phase*/  = 0.0f,
                                          IconTheme theme = IconTheme::Obsidian) {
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
            constexpr float kWMax = 0.086f;
            constexpr float kGap = 0.036f;
            constexpr float kWMin = 0.044f;
            const float nx = (2.0f * (static_cast<float>(x) + 0.5f) * invSize) - 1.0f;

            const float dBox = detail::sdRoundedBox(nx, ny, kBadgeHalf, kBadgeHalf, kBadgeR);
            const float badgeAlpha = detail::clamp01(0.5f - dBox / aa);
            if (badgeAlpha <= 0.0f) {
                continue;
            }

            // 1. Multi-stop badge surface + dual-lobe cobalt/violet/cyan underglow.
            const float vT = detail::clamp01((ny + kBadgeHalf) / (2.0f * kBadgeHalf));
            detail::Rgb c = vT < 0.55f
                                ? detail::mix(pal.badgeTop, pal.badgeMid, vT / 0.55f)
                                : detail::mix(pal.badgeMid, pal.badgeBottom, (vT - 0.55f) / 0.45f);

            const float coreGlow = std::exp(-((nx * nx) * 5.2f + (ny * ny) * 8.0f));
            const float leftLobe = std::exp(-(std::pow((nx + 0.42f) * 2.8f, 2.0f) + std::pow(ny * 4.2f, 2.0f)));
            const float rightLobe = std::exp(-(std::pow((nx - 0.42f) * 2.8f, 2.0f) + std::pow(ny * 4.2f, 2.0f)));

            c = detail::screen(c, pal.inkA, coreGlow * (theme == IconTheme::Obsidian ? 0.32f : 0.16f));
            c = detail::screen(c, pal.inkB, leftLobe * (theme == IconTheme::Obsidian ? 0.24f : 0.12f));
            c = detail::screen(c, pal.accent, rightLobe * (theme == IconTheme::Obsidian ? 0.28f : 0.14f));

            const float grain = detail::hash2(x, y) - 0.5f;
            c.r += grain * 0.010f;
            c.g += grain * 0.010f;
            c.b += grain * 0.010f;

            // Chamfered neon-ice bezel with top-edge specular sheen.
            const float outerRim = detail::clamp01(1.0f - std::abs(dBox + 0.011f) / 0.012f);
            const float innerRim = detail::clamp01(1.0f - std::abs(dBox + 0.034f) / 0.011f);
            const float topSheen = detail::clamp01(1.0f - std::max(ny + 0.85f, 0.0f) / 0.32f);
            c = detail::mix(c, pal.rimOuter, outerRim * 0.82f);
            c = detail::screen(c, pal.rimInner, innerRim * 0.52f + outerRim * topSheen * 0.35f);

            // 2. Contact shadow beneath the ribbon.
            {
                const float sx = nx - 0.028f;
                const float sy = ny - 0.052f;
                const detail::Hit sa = detail::closestOnStrand(sx, sy, strandA);
                const detail::Hit sb = detail::closestOnStrand(sx, sy, strandB);
                const float dA = sa.dist - detail::ribbonWidth(sa.x, kHalfSpan, kWMin, kWMax);
                const float dB = sb.dist - detail::ribbonWidth(sb.x, kHalfSpan, kWMin, kWMax);
                const float dS = std::min(dA, dB);
                const float shadowAlpha = std::exp(-std::max(dS, 0.0f) * 12.0f) * 0.36f;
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

            const float gapMask = 1.0f - detail::smoothstep(0.14f, 0.38f, std::abs(hb.x) / kHalfSpan);
            const float gapAlpha = detail::clamp01(0.5f - (dB - kGap) / aa) * gapMask;
            c = detail::mix(c, detail::mix(underlay, pal.shadow, 0.55f), gapAlpha);

            const float bAlpha = detail::clamp01(0.5f - dB / aa);
            if (bAlpha > 0.0f) {
                c = detail::mix(c, detail::shadeRibbon(pal, hb, wb, 1, nx, ny, aa), bAlpha);
            }

            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(size)
                                + static_cast<size_t>(x)) * 4;
            icon.pixels[idx + 0] = static_cast<uint8_t>(detail::clamp01(c.r) * 255.0f);
            icon.pixels[idx + 1] = static_cast<uint8_t>(detail::clamp01(c.g) * 255.0f);
            icon.pixels[idx + 2] = static_cast<uint8_t>(detail::clamp01(c.b) * 255.0f);
            icon.pixels[idx + 3] = static_cast<uint8_t>(badgeAlpha * 255.0f);
        }
    }

    return icon;
}

inline void applyAppIcon(GLFWwindow *window, IconTheme theme = IconTheme::Obsidian) {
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
    GeneratedIcon dockIcon = generateInfinityIcon(512, 0.0f, theme);
    setMacDockIconRGBA(dockIcon.pixels.data(), dockIcon.width, dockIcon.height);
#endif
}
