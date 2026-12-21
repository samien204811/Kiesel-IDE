#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// One crystal shape, shared by the splash screen and the dock icon
namespace KieselLogo {
    struct Point {
        float x, y;
    };

    struct Face {
        int count;
        int v[4];
        uint8_t r, g, b;
    };

    inline constexpr Point points[] = {
        {0.0f, -1.0f}, {-0.58f, -0.5f}, {0.58f, -0.5f}, {-0.58f, 0.5f},
        {0.58f, 0.5f}, {-0.1f, -0.42f}, {-0.1f, 0.58f}, {0.0f, 1.0f}
    };
    inline constexpr Face faces[] = {
        {3, {0, 5, 1}, 122, 162, 255}, {3, {0, 2, 5}, 184, 212, 255},
        {4, {1, 5, 6, 3}, 48, 82, 190}, {4, {5, 2, 4, 6}, 65, 105, 225},
        {3, {3, 6, 7}, 28, 48, 128}, {3, {6, 4, 7}, 40, 66, 164}
    };

    inline bool inside(const Face &f, float x, float y) {
        for (int i = 0; i < f.count; ++i) {
            const Point a = points[f.v[i]], b = points[f.v[(i + 1) % f.count]];
            if ((b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x) < 0.0f)
                return false;
        }
        return true;
    }

    // Straight-alpha RGBA: crystal on a deep-blue rounded square (macOS icon grid)
    inline std::vector<uint8_t> makeIconRGBA(int size = 1024) {
        std::vector<uint8_t> out(static_cast<size_t>(size) * size * 4, 0);
        constexpr int ss = 3;
        for (int py = 0; py < size; ++py) {
            for (int px = 0; px < size; ++px) {
                float r = 0, g = 0, b = 0;
                int hits = 0;
                for (int i = 0; i < ss * ss; ++i) {
                    const float x = (px + (i % ss + 0.5f) / ss) / size * 1024.0f - 512.0f;
                    const float y = (py + (i / ss + 0.5f) / ss) / size * 1024.0f - 512.0f;
                    const float qx = std::max(std::fabs(x) - 227.0f, 0.0f);
                    const float qy = std::max(std::fabs(y) - 227.0f, 0.0f);
                    if (qx * qx + qy * qy > 185.0f * 185.0f)
                        continue;
                    const float glow = std::max(0.0f, 1.0f - std::sqrt(x * x + y * y) / 440.0f);
                    float cr = 6 + 30 * glow, cg = 10 + 52 * glow, cb = 32 + 130 * glow;
                    for (const Face &f: faces) {
                        if (inside(f, x / 300.0f, y / 300.0f)) {
                            cr = f.r;
                            cg = f.g;
                            cb = f.b;
                            break;
                        }
                    }
                    r += cr;
                    g += cg;
                    b += cb;
                    ++hits;
                }
                if (hits == 0)
                    continue;
                uint8_t *p = &out[(static_cast<size_t>(py) * size + px) * 4];
                p[0] = static_cast<uint8_t>(r / hits);
                p[1] = static_cast<uint8_t>(g / hits);
                p[2] = static_cast<uint8_t>(b / hits);
                p[3] = static_cast<uint8_t>(255 * hits / (ss * ss));
            }
        }
        return out;
    }
}
