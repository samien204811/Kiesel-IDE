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
        Rgb paperTop, paperBottom, rim, ink, amber, shadow, sheen;
    };

    inline Palette makePalette(IconTheme theme) {
        if (theme == IconTheme::Obsidian) {
            return {
                {0.125f, 0.115f, 0.108f},
                {0.075f, 0.070f, 0.068f},
                {0.35f, 0.31f, 0.27f},
                {0.93f, 0.90f, 0.84f},
                {0.90f, 0.55f, 0.28f},
                {0.0f, 0.0f, 0.0f},
                {1.0f, 0.96f, 0.88f}
            };
        }
        return {
            {0.968f, 0.949f, 0.914f},
            {0.906f, 0.875f, 0.824f},
            {0.55f, 0.49f, 0.42f},
            {0.145f, 0.125f, 0.115f},
            {0.82f, 0.45f, 0.20f},
            {0.30f, 0.20f, 0.12f},
            {1.0f, 0.97f, 0.90f}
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

    // tone > 0 lightens toward white, tone < 0 darkens toward black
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

    // ---------------------------------------------------------------------------
    // The lemniscate is split into two open strands that each pass through the
    // crossing:  strand 0 = t in [0, pi],  strand 1 = t in [pi, 2pi].
    // ---------------------------------------------------------------------------
    inline std::vector<Vec2> buildStrand(int which, int samples, float halfSpan, float yScale) {
        constexpr float kPi = 3.14159265358979323846f;
        std::vector<Vec2> pts(static_cast<size_t>(samples) + 1);

        for (int i = 0; i <= samples; ++i) {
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
        float dist = 1e30f; // distance to centre line
        float x = 0.0f; // x of closest point on the centre line
        float u = 0.0f; // 0..1 position along the strand
        float ox = 0.0f; // unit vector from centre line toward the pixel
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

    // Calligraphic width: slim at the crossing, full in the lobes.
    inline float ribbonWidth(float x, float halfSpan, float wMin, float wMax) {
        return lerp(wMin, wMax, smoothstep(0.0f, 0.55f, std::abs(x) / halfSpan));
    }

    // Crystal-cut shading for one point of a strand.
    inline Rgb shadeRibbon(const Palette &pal,
                           const Hit &h,
                           float w,
                           int which,
                           float nx,
                           float ny,
                           float aa,
                           float sheenCenter) {
        constexpr float kTwoPi = 6.28318530717958647692f;

        // Colour flows around the whole loop: amber on one strand at the crossing,
        // ink on the other, blending to a mid tone at the tips.
        const float T = 0.5f * static_cast<float>(which) + 0.5f * h.u;
        const float k = 0.5f + 0.5f * std::sin(kTwoPi * T);
        const Rgb base = mix(pal.ink, pal.amber, k);

        // Three facets across the strip: flat centre, mid bevel, steep outer bevel.
        const float f = clamp01(h.dist / w);
        const float soft = std::min(1.5f * aa / w, 0.25f) + 0.015f;
        const float fq = 0.45f * smoothstep(0.30f - soft, 0.30f + soft, f)
                         + 0.35f * smoothstep(0.68f - soft, 0.68f + soft, f);

        const float nxv = h.ox * fq;
        const float nyv = h.oy * fq;
        const float nzv = std::sqrt(std::max(1.0f - fq * fq, 0.0f));

        // Light from the top-left, normalised
        constexpr float Lx = -0.4511f, Ly = -0.5514f, Lz = 0.7018f;
        constexpr float Hx = -0.2445f, Hy = -0.2989f, Hz = 0.9225f; // half vector (view = +z)

        const float lit = nxv * Lx + nyv * Ly + nzv * Lz;
        const float spec = std::pow(std::max(nxv * Hx + nyv * Hy + nzv * Hz, 0.0f), 30.0f);

        float tone = (lit - 0.70f) * 0.45f;
        tone -= 0.06f * smoothstep(0.85f, 1.0f, f); // fine dark edge for definition

        // Moving sheen band (the "dynamic" part)
        const float q = 0.5f + 0.45f * (0.75f * nx - 0.65f * ny);
        const float d = (q - sheenCenter) / 0.07f;
        const float band = std::exp(-d * d);

        Rgb c = shade(base, tone);
        return mix(c, pal.sheen, clamp01(spec * 0.55f + band * 0.45f));
    }
} // namespace detail

// phase in [0,1): 0..0.45 sweeps a sheen across the ribbon, the rest is a pause.
inline GeneratedIcon generateInfinityIcon(int size = 256,
                                          float phase = 0.26f,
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
    constexpr float kYScale = 1.35f; // opens the lobes vertically
    constexpr float kWMin = 0.040f; // half-width at the crossing
    constexpr float kWMax = 0.078f; // half-width in the lobes
    constexpr float kGap = 0.028f; // paper gap around the "over" strand
    constexpr float kBadgeHalf = 0.90f;
    constexpr float kBadgeR = 0.30f;

    const detail::Palette pal = detail::makePalette(theme);
    const std::vector<detail::Vec2> strandA = detail::buildStrand(0, kSamples, kHalfSpan, kYScale);
    const std::vector<detail::Vec2> strandB = detail::buildStrand(1, kSamples, kHalfSpan, kYScale);

    const float sweep = detail::smoothstep(0.0f, 1.0f, detail::clamp01(phase / 0.45f));
    const float sheenCenter = detail::lerp(-0.45f, 1.45f, sweep);

    const float invSize = 1.0f / static_cast<float>(size);
    const float aa = 2.2f * invSize;

    for (int y = 0; y < size; ++y) {
        const float ny = (2.0f * (static_cast<float>(y) + 0.5f) * invSize) - 1.0f;

        for (int x = 0; x < size; ++x) {
            const float nx = (2.0f * (static_cast<float>(x) + 0.5f) * invSize) - 1.0f;

            // 1. Badge
            const float dBox = detail::sdRoundedBox(nx, ny, kBadgeHalf, kBadgeHalf, kBadgeR);
            const float badgeAlpha = detail::clamp01(0.5f - dBox / aa);
            if (badgeAlpha <= 0.0f) {
                continue;
            }

            // 2. Paper: vertical gradient, soft top-left light, faint grain, thin rim
            detail::Rgb c = detail::mix(pal.paperTop,
                                        pal.paperBottom,
                                        detail::clamp01((ny + kBadgeHalf) / (2.0f * kBadgeHalf)));
            const float vig = detail::clamp01(std::hypot(nx + 0.25f, ny + 0.35f) / 1.5f);
            c = detail::shade(c, 0.04f * (0.6f - vig));

            const float grain = detail::hash2(x, y) - 0.5f;
            c.r += grain * 0.012f;
            c.g += grain * 0.012f;
            c.b += grain * 0.012f;

            const float rim = detail::clamp01(1.0f - std::abs(dBox + 0.010f) / 0.012f);
            c = detail::mix(c, pal.rim, rim * 0.55f);

            // 3. Soft drop shadow of the whole ribbon (offset down-right)
            {
                const float sx = nx - 0.018f;
                const float sy = ny - 0.034f;
                const detail::Hit sa = detail::closestOnStrand(sx, sy, strandA);
                const detail::Hit sb = detail::closestOnStrand(sx, sy, strandB);
                const float dA = sa.dist - detail::ribbonWidth(sa.x, kHalfSpan, kWMin, kWMax);
                const float dB = sb.dist - detail::ribbonWidth(sb.x, kHalfSpan, kWMin, kWMax);
                const float dS = std::min(dA, dB);
                const float shadowAlpha = std::exp(-std::max(dS, 0.0f) * 16.0f) * 0.20f;
                c = detail::mix(c, pal.shadow, shadowAlpha);
            }
            const detail::Rgb underlay = c; // what the gap reveals

            // 4. Strand A (under)
            const detail::Hit ha = detail::closestOnStrand(nx, ny, strandA);
            const float wa = detail::ribbonWidth(ha.x, kHalfSpan, kWMin, kWMax);
            const float aAlpha = detail::clamp01(0.5f - (ha.dist - wa) / aa);
            if (aAlpha > 0.0f) {
                c = detail::mix(c,
                                detail::shadeRibbon(pal, ha, wa, 0, nx, ny, aa, sheenCenter),
                                aAlpha);
            }

            // 5. Gap around strand B, only near the crossing, then strand B (over)
            const detail::Hit hb = detail::closestOnStrand(nx, ny, strandB);
            const float wb = detail::ribbonWidth(hb.x, kHalfSpan, kWMin, kWMax);
            const float dB = hb.dist - wb;

            const float gapMask = 1.0f
                                  - detail::smoothstep(0.10f, 0.30f, std::abs(hb.x) / kHalfSpan);
            const float gapAlpha = detail::clamp01(0.5f - (dB - kGap) / aa) * gapMask;
            c = detail::mix(c, underlay, gapAlpha);

            const float bAlpha = detail::clamp01(0.5f - dB / aa);
            if (bAlpha > 0.0f) {
                c = detail::mix(c,
                                detail::shadeRibbon(pal, hb, wb, 1, nx, ny, aa, sheenCenter),
                                bAlpha);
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
        generateInfinityIcon(256, 0.26f, theme),
        generateInfinityIcon(64, 0.26f, theme),
        generateInfinityIcon(32, 0.26f, theme),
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

// Optional: call once per frame with glfwGetTime(). Re-renders only ~10x/second
// and replays a sheen sweep every `periodSeconds`. Handy for a "build finished"
// flourish or a splash screen; for a permanent animation keep the fps low.
inline void tickAppIcon(GLFWwindow *window,
                        double timeSeconds,
                        double fps = 10.0,
                        double periodSeconds = 6.0,
                        IconTheme theme = IconTheme::Paper) {
    if (!window) {
        return;
    }

    static long long lastFrame = -1;
    const auto frame = static_cast<long long>(timeSeconds * fps);
    if (frame == lastFrame) {
        return;
    }
    lastFrame = frame;

    const auto phase = static_cast<float>(std::fmod(timeSeconds, periodSeconds) / periodSeconds);
    GeneratedIcon icon = generateInfinityIcon(96, phase, theme);

    GLFWimage image{icon.width, icon.height, icon.pixels.data()};
    glfwSetWindowIcon(window, 1, &image);

#ifdef __APPLE__
    setMacDockIconRGBA(icon.pixels.data(), icon.width, icon.height);
#endif
}
