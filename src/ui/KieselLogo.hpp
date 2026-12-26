#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace detail {
    struct Vec2 {
        float x, y;
    };

    // Parametric two-strand woven lemniscate shared by the splash screen and dock icon
    inline std::vector<Vec2> buildStrand(int strand, int n, float span, float aspect = 1.35f) {
        constexpr float kPi = 3.14159265358979323846f;
        std::vector<Vec2> pts(static_cast<size_t>(n));
        const float phase0 = strand == 0 ? 0.0f : kPi;
        for (int i = 0; i < n; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(n);
            const float a = phase0 + kPi * u;
            const float s = std::sin(a);
            const float c = std::cos(a);
            const float denom = 1.0f + s * s;
            pts[static_cast<size_t>(i)] = {
                (span * aspect * c) / denom,
                (span * 1.18f * s * c) / denom
            };
        }
        return pts;
    }

    // Tapered ribbon half-width (thicker at outer lobes, sleeker through the center weave)
    inline float ribbonWidth(float x, float span, float minHalfW, float maxHalfW) {
        const float t = std::min(1.0f, std::fabs(x) / std::max(1e-4f, span * 1.35f));
        const float smooth = t * t * (3.0f - 2.0f * t);
        return minHalfW + (maxHalfW - minHalfW) * smooth;
    }
} // namespace detail

// Shared dock icon rasterizer matching the splash screen's woven infinity ribbon
namespace KieselLogo {
    namespace detail {
        struct Sample {
            float x, y;
            float nx, ny;
            float halfW;
            float r, g, b;
        };

        inline float distToSegmentSq(float px, float py, float ax, float ay, float bx, float by, float &outT) {
            const float vx = bx - ax, vy = by - ay;
            const float wx = px - ax, wy = py - ay;
            const float lenSq = vx * vx + vy * vy;
            outT = lenSq > 1e-8f ? std::clamp((wx * vx + wy * vy) / lenSq, 0.0f, 1.0f) : 0.0f;
            const float dx = ax + vx * outT - px;
            const float dy = ay + vy * outT - py;
            return dx * dx + dy * dy;
        }

        // Evaluates ribbon coverage and shading for one strand (0 = under, 1 = over)
        inline bool evalStrand(const std::vector<Sample> &pts, float px, float py,
                               float &outR, float &outG, float &outB, float &outAlpha, float &outDistRatio) {
            const int n = static_cast<int>(pts.size());
            float bestD2 = 1e9f;
            int bestIdx = 0;
            float bestT = 0.0f;

            for (int i = 0; i < n; ++i) {
                const int j = (i + 1) % n;
                float t = 0.0f;
                const float d2 = distToSegmentSq(px, py, pts[i].x, pts[i].y, pts[j].x, pts[j].y, t);
                if (d2 < bestD2) {
                    bestD2 = d2;
                    bestIdx = i;
                    bestT = t;
                }
            }

            const Sample &a = pts[bestIdx];
            const Sample &b = pts[(bestIdx + 1) % n];
            const float hw = a.halfW + (b.halfW - a.halfW) * bestT;
            const float dist = std::sqrt(bestD2);
            outDistRatio = dist / std::max(1e-4f, hw);

            // Soft 1.5px-equivalent anti-aliased edge
            const float edge = 0.045f;
            if (outDistRatio > 1.0f + edge) return false;

            outAlpha = outDistRatio <= 1.0f - edge
                           ? 1.0f
                           : std::clamp(0.5f - (outDistRatio - 1.0f) / (2.0f * edge), 0.0f, 1.0f);

            // Signed cross-section offset (-1 to +1) for the upper specular glass ridge
            const float cx = a.x + (b.x - a.x) * bestT;
            const float cy = a.y + (b.y - a.y) * bestT;
            const float nx = a.nx + (b.nx - a.nx) * bestT;
            const float ny = a.ny + (b.ny - a.ny) * bestT;
            const float signedOff = ((px - cx) * nx + (py - cy) * ny) / std::max(1e-4f, hw);

            float r = a.r + (b.r - a.r) * bestT;
            float g = a.g + (b.g - a.g) * bestT;
            float bCol = a.b + (b.b - a.b) * bestT;

            // Specular highlight ridge matching splash screen's band(-0.58f, -0.14f)
            if (signedOff > -0.60f && signedOff < -0.12f) {
                const float ridge = 1.0f - std::fabs(signedOff + 0.36f) / 0.24f;
                const float lift = 0.32f * std::max(0.0f, ridge);
                r += (240.0f - r) * lift;
                g += (248.0f - g) * lift;
                bCol += (255.0f - bCol) * lift;
            }

            outR = r;
            outG = g;
            outB = bCol;
            return true;
        }
    } // namespace detail

    // Straight-alpha RGBA: woven Kiesel infinity ribbon on a macOS rounded-square tile
    inline std::vector<uint8_t> makeIconRGBA(int size = 1024) {
        constexpr int kN = 256;
        constexpr float kSpan = 0.64f;
        constexpr float kTau = 6.28318530717958647692f;

        const auto buildSamples = [&](int strand) {
            const auto raw = ::detail::buildStrand(strand, kN, kSpan, 1.35f);
            std::vector<detail::Sample> s(kN);
            for (int i = 0; i < kN; ++i) {
                const auto &prev = raw[(i + kN - 2) % kN];
                const auto &curr = raw[i];
                const auto &next = raw[(i + 2) % kN];
                const float dx = next.x - prev.x;
                const float dy = next.y - prev.y;
                const float len = std::max(1e-6f, std::sqrt(dx * dx + dy * dy));

                // Same cobalt -> cyan-mint -> violet palette sweep as the splash banner
                const float u = static_cast<float>(strand * kN + i) / static_cast<float>(2 * kN);
                const float sn = 0.5f + 0.5f * std::sin(kTau * u);
                const float cs = 0.5f + 0.5f * std::cos(kTau * u);
                const float r = 42.0f + (178.0f - 42.0f) * (sn * 0.75f + (1.0f - cs) * 0.25f);
                const float g = 110.0f + (228.0f - 110.0f) * cs;
                const float b = 255.0f + (232.0f - 255.0f) * (0.5f * sn);

                s[i] = {
                    curr.x, curr.y,
                    -dy / len, dx / len,
                    ::detail::ribbonWidth(curr.x, kSpan, 0.046f, 0.088f),
                    r, g, b
                };
            }
            return s;
        };

        const auto strandA = buildSamples(0);
        const auto strandB = buildSamples(1);

        std::vector<uint8_t> out(static_cast<size_t>(size) * size * 4, 0);
        for (int py = 0; py < size; ++py) {
            for (int px = 0; px < size; ++px) {
                constexpr int ss = 3;
                float accR = 0.0f, accG = 0.0f, accB = 0.0f;
                int hits = 0;

                for (int i = 0; i < ss * ss; ++i) {
                    const float x = (px + (i % ss + 0.5f) / ss) / size * 1024.0f - 512.0f;
                    const float y = (py + (i / ss + 0.5f) / ss) / size * 1024.0f - 512.0f;

                    // Standard macOS Big Sur / Sequoia icon squircle mask (824x824 inner rect, r=185)
                    const float qx = std::max(std::fabs(x) - 227.0f, 0.0f);
                    const float qy = std::max(std::fabs(y) - 227.0f, 0.0f);
                    if (qx * qx + qy * qy > 185.0f * 185.0f) continue;

                    // Deep obsidian-cobalt radial background matching the splash banner
                    const float radial = std::max(0.0f, 1.0f - std::sqrt(x * x + y * y) / 460.0f);
                    const float diag = std::clamp((x - y + 824.0f) / 1648.0f, 0.0f, 1.0f);
                    float cr = 8.0f + 12.0f * diag + 26.0f * radial * radial;
                    float cg = 10.0f + 14.0f * diag + 54.0f * radial * radial;
                    float cb = 18.0f + 22.0f * diag + 148.0f * radial * radial;

                    // Normalized coordinates for the ribbon (340px unit scale fits comfortably inside 824px tile)
                    const float nx = x / 340.0f;
                    const float ny = y / 340.0f;

                    // Soft ambient bloom under the infinity loops
                    const float lobeDist = std::sqrt(nx * nx * 0.65f + ny * ny * 1.35f);
                    const float bloom = std::max(0.0f, 1.0f - lobeDist / 0.95f);
                    cr += 28.0f * bloom * bloom;
                    cg += 86.0f * bloom * bloom;
                    cb += 195.0f * bloom * bloom;

                    // Composite Strand A (under)
                    float rA = 0, gA = 0, bA = 0, aA = 0, dA = 2.0f;
                    if (detail::evalStrand(strandA, nx, ny, rA, gA, bA, aA, dA)) {
                        cr = cr * (1.0f - aA) + rA * aA;
                        cg = cg * (1.0f - aA) + gA * aA;
                        cb = cb * (1.0f - aA) + bA * aA;
                    }

                    // Composite Strand B (over) with weave shadow gap at the center crossing
                    float rB = 0, gB = 0, bB = 0, aB = 0, dB = 2.0f;
                    const bool hitB = detail::evalStrand(strandB, nx, ny, rB, gB, bB, aB, dB);
                    if (std::fabs(nx) < 0.22f * kSpan && dB < 1.38f) {
                        const float gapMask = std::clamp((1.38f - dB) / 0.35f, 0.0f, 1.0f) * 0.88f;
                        cr = cr * (1.0f - gapMask) + 8.0f * gapMask;
                        cg = cg * (1.0f - gapMask) + 10.0f * gapMask;
                        cb = cb * (1.0f - gapMask) + 18.0f * gapMask;
                    }
                    if (hitB) {
                        cr = cr * (1.0f - aB) + rB * aB;
                        cg = cg * (1.0f - aB) + gB * aB;
                        cb = cb * (1.0f - aB) + bB * aB;
                    }

                    accR += cr;
                    accG += cg;
                    accB += cb;
                    ++hits;
                }

                if (hits == 0) continue;
                uint8_t *p = &out[(static_cast<size_t>(py) * size + px) * 4];
                p[0] = static_cast<uint8_t>(std::clamp(accR / hits, 0.0f, 255.0f));
                p[1] = static_cast<uint8_t>(std::clamp(accG / hits, 0.0f, 255.0f));
                p[2] = static_cast<uint8_t>(std::clamp(accB / hits, 0.0f, 255.0f));
                p[3] = static_cast<uint8_t>(255 * hits / (ss * ss));
            }
        }
        return out;
    }
} // namespace KieselLogo
