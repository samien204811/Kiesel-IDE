#pragma once

#include "AppIcon.hpp" // your logo header (must declare ::detail::buildStrand and ::detail::ribbonWidth)
#include "imgui.h"
#include "imgui_internal.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <vector>

#if defined(__APPLE__)
#include <AudioToolbox/AudioToolbox.h>
#include <atomic>
#include <chrono>
#include <thread>
#endif

namespace SplashScreen {
    constexpr float kBannerWidth = 660.0f;
    constexpr float kBannerHeight = 370.0f;

    namespace detail {
        constexpr float kDrawStart = 0.16f, kClose = 1.42f;
        constexpr float kExit = 2.75f, kDuration = 3.25f;
        constexpr float kTau = 6.2831853f;
        constexpr int kN = 256;
        constexpr float kSpan = 0.64f;

        inline float clamp01(float x) { return ImClamp(x, 0.0f, 1.0f); }
        inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

        inline float easeOut(const float t, float start, float length) {
            const float x = 1.0f - clamp01((t - start) / std::max(0.0001f, length));
            return 1.0f - x * x * x * x;
        }

        inline float easeInOut(float t, float start, float length) {
            const float x = clamp01((t - start) / std::max(0.0001f, length));
            return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
        }

        inline ImU32 rgba(int r, int g, int b, float a) {
            return IM_COL32(ImClamp(r, 0, 255), ImClamp(g, 0, 255), ImClamp(b, 0, 255),
                            static_cast<int>(255.0f * clamp01(a)));
        }

        // 3-stop smooth color ramp for rich JetBrains-style gradients
        inline void palette(float u, int &r, int &g, int &b) {
            // Stop 0: Electric Cobalt (56, 130, 255)
            // Stop 1: Cyan / Mint     (45, 226, 214)
            // Stop 2: Violet / Coral  (168, 92, 255)
            const float s = 0.5f + 0.5f * std::sin(kTau * u);
            const float c = 0.5f + 0.5f * std::cos(kTau * u);
            r = static_cast<int>(lerpf(42.0f, 178.0f, s * 0.75f + (1.0f - c) * 0.25f));
            g = static_cast<int>(lerpf(110.0f, 228.0f, c));
            b = static_cast<int>(lerpf(255.0f, 232.0f, 0.5f * s));
        }

        inline void softGlow(ImDrawList *dl, ImVec2 c, float rx, float ry, int r, int g, int b, float a) {
            if (a <= 0.003f || rx <= 0.5f || ry <= 0.5f) return;
            constexpr int n = 48, rings = 5;
            const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
            dl->PrimReserve(n * rings * 6, n * (rings + 1));
            const unsigned base = dl->_VtxCurrentIdx;
            for (int k = 0; k <= rings; ++k) {
                const float f = static_cast<float>(k) / rings;
                const ImU32 col = rgba(r, g, b, a * std::pow(1.0f - f, 2.2f));
                for (int i = 0; i < n; ++i) {
                    const float an = kTau * i / n;
                    dl->PrimWriteVtx(ImVec2(c.x + std::cos(an) * rx * f, c.y + std::sin(an) * ry * f), uv, col);
                }
            }
            for (int k = 0; k < rings; ++k) {
                for (int i = 0; i < n; ++i) {
                    const unsigned a0 = base + k * n + i, a1 = base + k * n + (i + 1) % n;
                    for (unsigned v: {a0, a0 + n, a1 + n, a0, a1 + n, a1}) {
                        dl->PrimWriteIdx(static_cast<ImDrawIdx>(v));
                    }
                }
            }
        }

        struct Node {
            ImVec2 p, n;
            float w{};
            int r{}, g{}, b{};
        };

        inline void band(ImDrawList *dl, const Node &a, const Node &b, float lo, float hi,
                         float grow, ImU32 ca, ImU32 cb) {
            const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
            const auto edge = [](const Node &q, float off, float extra) {
                const float d = q.w * off + extra;
                return ImVec2(q.p.x + q.n.x * d, q.p.y + q.n.y * d);
            };
            const ImU32 za = ca & ~IM_COL32_A_MASK, zb = cb & ~IM_COL32_A_MASK;
            constexpr float aa = 1.25f;
            const ImVec2 pa[4] = {
                edge(a, lo, -grow - aa), edge(a, lo, -grow), edge(a, hi, grow), edge(a, hi, grow + aa)
            };
            const ImVec2 pb[4] = {
                edge(b, lo, -grow - aa), edge(b, lo, -grow), edge(b, hi, grow), edge(b, hi, grow + aa)
            };
            const ImU32 colA[4] = {za, ca, ca, za}, colB[4] = {zb, cb, cb, zb};
            for (int k = 0; k < 3; ++k) {
                dl->PrimReserve(6, 4);
                const unsigned base = dl->_VtxCurrentIdx;
                for (unsigned v: {0u, 1u, 2u, 0u, 2u, 3u}) {
                    dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + v));
                }
                dl->PrimWriteVtx(pa[k], uv, colA[k]);
                dl->PrimWriteVtx(pb[k], uv, colB[k]);
                dl->PrimWriteVtx(pb[k + 1], uv, colB[k + 1]);
                dl->PrimWriteVtx(pa[k + 1], uv, colA[k + 1]);
            }
        }

        inline void infinity(ImDrawList *dl, ImVec2 center, float unit, float t, float alpha) {
            static const auto strandA = ::detail::buildStrand(0, kN, kSpan, 1.35f);
            static const auto strandB = ::detail::buildStrand(1, kN, kSpan, 1.35f);
            constexpr int total = 2 * kN;

            const float reveal = easeInOut(t, kDrawStart, kClose - kDrawStart);
            const int drawn = static_cast<int>(reveal * total);
            if (drawn < 2 || alpha <= 0.003f) return;

            const auto raw = [&](int i) {
                i = (i + total) % total;
                const auto &q = (i < kN ? strandA : strandB)[static_cast<size_t>(i % kN)];
                return ImVec2(q.x, q.y);
            };

            const float lap = std::max(0.0f, t - kClose) * 0.72f;
            static std::array<Node, total> nodes;
            for (int i = 0; i < total; ++i) {
                const ImVec2 q = raw(i), prev = raw(i - 3), next = raw(i + 3);
                ImVec2 d(next.x - prev.x, next.y - prev.y);
                const float len = std::max(1e-6f, std::sqrt(d.x * d.x + d.y * d.y));
                const float u = static_cast<float>(i) / total;

                int br = 0, bg = 0, bb = 0;
                palette(u + t * 0.08f, br, bg, bb);

                float g = std::fmod(u - lap + 10.0f, 0.5f);
                g = std::min(g, 0.5f - g) / 0.032f;
                const float shine = t > kClose ? std::exp(-g * g) * 0.94f : 0.0f;

                nodes[i] = {
                    ImVec2(center.x + q.x * unit, center.y + q.y * unit),
                    ImVec2(-d.y / len, d.x / len),
                    ::detail::ribbonWidth(q.x, kSpan, 0.044f, 0.084f) * unit,
                    static_cast<int>(lerpf(static_cast<float>(br), 255.0f, shine)),
                    static_cast<int>(lerpf(static_cast<float>(bg), 252.0f, shine)),
                    static_cast<int>(lerpf(static_cast<float>(bb), 245.0f, shine))
                };
            }

            // Multi-hued atmospheric bloom under the ribbon
            for (int i = 0; i < drawn; i += 14) {
                softGlow(dl, nodes[i].p, nodes[i].w * 3.8f, nodes[i].w * 3.8f,
                         nodes[i].r, nodes[i].g, nodes[i].b, 0.11f * alpha);
            }

            const auto segment = [&](int i) {
                const Node &a = nodes[i], &b = nodes[(i + 1) % total];
                const ImU32 ca = rgba(a.r, a.g, a.b, alpha), cb = rgba(b.r, b.g, b.b, alpha);
                band(dl, a, b, -1.0f, 1.0f, 0.0f, ca, cb);
                // Specular glass ridge along upper bevel
                band(dl, a, b, -0.58f, -0.14f, 0.0f,
                     rgba(240, 248, 255, 0.36f * alpha),
                     rgba(240, 248, 255, 0.36f * alpha));
            };
            const int last = reveal >= 1.0f ? total : drawn - 1;
            for (int i = 0; i < std::min(last, kN); ++i) segment(i);

            // Deep shadow cutout where strand B weaves over strand A
            const int overEnd = std::min(last, total);
            for (int i = kN; i < overEnd; ++i) {
                const auto &q = strandB[static_cast<size_t>(i - kN)];
                if (std::fabs(q.x) > 0.22f * kSpan) continue;
                const ImU32 gap = rgba(10, 12, 22, alpha);
                band(dl, nodes[i], nodes[(i + 1) % total], -1.0f, 1.0f, 0.026f * unit, gap, gap);
            }
            for (int i = kN; i < overEnd; ++i) segment(i);

            // Hot plasma pen tip while drawing
            if (reveal < 1.0f) {
                const int endIdx = std::max(0, drawn - 1);
                for (const Node *e: {&nodes[0], &nodes[endIdx]}) {
                    dl->AddCircleFilled(e->p, e->w, rgba(e->r, e->g, e->b, alpha), 32);
                }
                const Node &head = nodes[endIdx];
                softGlow(dl, head.p, head.w * 6.5f, head.w * 6.5f, 120, 210, 255, 0.85f * alpha);
                softGlow(dl, head.p, head.w * 12.0f, head.w * 0.75f, 210, 245, 255, 0.92f * alpha);
                dl->AddCircleFilled(head.p, head.w * 0.65f, rgba(255, 255, 255, alpha), 24);
            }
        }

        // Miniature vector infinity badge inside the top-left app icon tile
        inline void drawMiniIconGlyph(ImDrawList *dl, ImVec2 c, float r, float alpha) {
            constexpr int segs = 48;
            ImVec2 pts[segs + 1];
            for (int i = 0; i <= segs; ++i) {
                const float a = kTau * i / segs;
                const float denom = 1.0f + std::sin(a) * std::sin(a);
                pts[i] = ImVec2(c.x + (r * std::cos(a)) / denom,
                                c.y + (r * 0.82f * std::sin(a) * std::cos(a)) / denom);
            }
            dl->AddPolyline(pts, segs + 1, rgba(255, 255, 255, 0.95f * alpha), ImDrawFlags_Closed, 2.2f);
        }

        inline void leftAlignedText(ImDrawList *dl, ImFont *font, float size, ImVec2 pos, float spacing,
                                    const char *text, int r, int g, int b, float t, float start, float alpha) {
            if (alpha <= 0.003f) return;
            float width = 0.0f;
            for (const char *c = text; *c; ++c) {
                width += font->CalcTextSizeA(size, FLT_MAX, 0.0f, c, c + 1).x + spacing;
            }
            float x = pos.x;
            const float sweep = pos.x - width * 0.4f + easeInOut(t, start + 0.12f, 0.80f) * width * 1.7f;
            for (int i = 0; text[i]; ++i) {
                const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text + i, text + i + 1).x;
                const float in = easeOut(t, start + i * 0.028f, 0.42f);
                const float d = (x + w * 0.5f - sweep) / std::max(1.0f, size);
                const float shine = std::exp(-d * d);
                const auto lift = [&](int c) { return c + static_cast<int>((255 - c) * shine); };
                dl->AddText(font, size, ImVec2(x + (1.0f - in) * 6.0f, pos.y + (1.0f - in) * size * 0.18f),
                            rgba(lift(r), lift(g), lift(b), in * alpha), text + i, text + i + 1);
                x += w + spacing;
            }
        }
    } // namespace detail

    namespace audio {
        inline void playBootChime() {
#if defined(__APPLE__)
            std::thread([]() {
                constexpr double kSampleRate = 44100.0;
                constexpr double kDuration = 3.25;
                constexpr double kTwoPi = 6.28318530717958647692;
                constexpr auto totalFrames = static_cast<size_t>(kSampleRate * kDuration);
                std::vector<float> samples(totalFrames, 0.0f);

                const auto addPartial = [&](double start, double dur, double freq, double amp,
                                            double attack, double decay, double detune = 1.0) {
                    const auto i0 = static_cast<size_t>(start * kSampleRate);
                    const size_t i1 = std::min(totalFrames, static_cast<size_t>((start + dur) * kSampleRate));
                    for (size_t i = i0; i < i1; ++i) {
                        const double t = (i - i0) / kSampleRate;
                        const double rel = std::min(1.0, (dur - t) / 0.14);
                        const double env = std::min(1.0, t / std::max(0.001, attack))
                                           * std::exp(-t * decay) * rel;
                        const double s1 = std::sin(kTwoPi * freq * t);
                        const double s2 = std::sin(kTwoPi * freq * detune * t);
                        samples[i] += static_cast<float>(amp * env * (0.72 * s1 + 0.28 * s2));
                    }
                };

                const auto quartzBell = [&](double start, double freq, double amp, double decay) {
                    const double dur = std::min(1.9, kDuration - start);
                    addPartial(start, dur, freq, amp * 0.85, 0.004, decay, 1.0018);
                    addPartial(start, dur, freq * 2.0, amp * 0.26, 0.002, decay * 2.1, 0.9985);
                    addPartial(start, dur, freq * 2.756, amp * 0.14, 0.0015, decay * 3.8, 1.0);
                    addPartial(start, dur, freq * 4.07, amp * 0.06, 0.001, decay * 5.2, 1.0);
                };

                addPartial(0.15, 2.20, 73.42, 0.045, 0.95, 0.45, 1.002);
                addPartial(0.20, 2.10, 146.83, 0.025, 1.10, 0.65, 0.999);

                quartzBell(0.58, 440.00, 0.075, 3.6);
                quartzBell(0.98, 587.33, 0.090, 3.4);
                quartzBell(1.42, 880.00, 0.145, 1.85);

                {
                    constexpr auto i0 = static_cast<size_t>(1.42 * kSampleRate);
                    constexpr auto i1 = std::min(totalFrames, static_cast<size_t>(2.40 * kSampleRate));
                    double phase = 0.0;
                    for (size_t i = i0; i < i1; ++i) {
                        const double t = (i - i0) / kSampleRate;
                        const double f = 55.0 + 78.0 * std::exp(-t * 14.0);
                        phase += kTwoPi * f / kSampleRate;
                        const double env = std::exp(-t * 5.2);
                        samples[i] += static_cast<float>(0.18 * env * std::sin(phase));
                    }
                }

                addPartial(1.42, 1.65, 293.66, 0.055, 0.02, 1.35, 1.0012);
                addPartial(1.44, 1.60, 440.00, 0.045, 0.02, 1.55, 0.9990);
                addPartial(1.46, 1.55, 659.25, 0.035, 0.02, 1.85, 1.0020);
                addPartial(1.50, 1.45, 1174.66, 0.028, 0.01, 2.60, 1.0008);

                constexpr auto tap1 = static_cast<size_t>(0.17 * kSampleRate);
                constexpr auto tap2 = static_cast<size_t>(0.34 * kSampleRate);
                for (size_t i = tap2; i < totalFrames; ++i) {
                    samples[i] += samples[i - tap1] * 0.16f + samples[i - tap2] * 0.06f;
                }

                float peak = 0.0f;
                for (float v: samples) peak = std::max(peak, std::fabs(v));
                const float gain = peak > 0.0f ? 0.65f / peak : 0.0f;
                constexpr auto fade = static_cast<size_t>(0.38 * kSampleRate);
                for (size_t i = 0; i < totalFrames; ++i) {
                    const float tail = std::min(1.0f, static_cast<float>(totalFrames - i) / fade);
                    samples[i] = std::tanh(samples[i] * gain * tail * 1.15f) * 0.85f;
                }

                AudioStreamBasicDescription fmt{};
                fmt.mSampleRate = kSampleRate;
                fmt.mFormatID = kAudioFormatLinearPCM;
                fmt.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
                fmt.mFramesPerPacket = 1;
                fmt.mChannelsPerFrame = 1;
                fmt.mBitsPerChannel = 32;
                fmt.mBytesPerFrame = sizeof(float);
                fmt.mBytesPerPacket = sizeof(float);

                struct QueueCtx {
                    const float *data;
                    size_t totalFrames;
                    size_t cursor;
                    std::atomic<bool> done;
                } ctx{samples.data(), totalFrames, 0, {false}};

                AudioQueueRef queue = nullptr;
                auto cb = [](void *inUserData, AudioQueueRef inAQ, AudioQueueBufferRef inBuffer) {
                    auto *c = static_cast<QueueCtx *>(inUserData);
                    const size_t cap = inBuffer->mAudioDataBytesCapacity / sizeof(float);
                    const size_t n = std::min(cap, c->totalFrames - c->cursor);
                    if (n == 0) {
                        if (!c->done.exchange(true)) AudioQueueStop(inAQ, false);
                        return;
                    }
                    std::memcpy(inBuffer->mAudioData, c->data + c->cursor, n * sizeof(float));
                    c->cursor += n;
                    inBuffer->mAudioDataByteSize = static_cast<UInt32>(n * sizeof(float));
                    AudioQueueEnqueueBuffer(inAQ, inBuffer, 0, nullptr);
                };

                if (AudioQueueNewOutput(&fmt, cb, &ctx, nullptr, nullptr, 0, &queue) != noErr) return;

                constexpr UInt32 kBufFrames = 2048;
                std::array<AudioQueueBufferRef, 3> bufs{};
                for (auto &buf: bufs) {
                    if (AudioQueueAllocateBuffer(queue, kBufFrames * sizeof(float), &buf) == noErr) {
                        cb(&ctx, queue, buf);
                    }
                }

                if (AudioQueueStart(queue, nullptr) == noErr) {
                    while (!ctx.done) std::this_thread::sleep_for(std::chrono::milliseconds(20));
                    std::this_thread::sleep_for(std::chrono::milliseconds(160));
                }
                AudioQueueDispose(queue, true);
            }).detach();
#endif
        }
    } // namespace audio

    inline bool render(ImFont *font, const char *versionText = "2026.1 EAP", bool standaloneWindow = false) {
        using namespace detail;

        static double startTime = ImGui::GetTime();
        static const bool chimeStarted = []() {
            audio::playBootChime();
            return true;
        }();
        (void) chimeStarted;

        auto t = static_cast<float>(ImGui::GetTime() - startTime);
        if (t > 0.25f && t < kExit && (ImGui::IsMouseClicked(ImGuiMouseButton_Left)
                                       || ImGui::IsKeyPressed(ImGuiKey_Escape)
                                       || ImGui::IsKeyPressed(ImGuiKey_Space)
                                       || ImGui::IsKeyPressed(ImGuiKey_Enter))) {
            startTime = ImGui::GetTime() - kExit;
            t = kExit;
        }
        if (t >= kDuration) return false;

        const float enterP = easeOut(t, 0.0f, 0.34f);
        const float exitP = clamp01((t - kExit) / (kDuration - kExit));
        const float alpha = (1.0f - easeInOut(t, kExit, kDuration - kExit)) * enterP;
        const float textAlpha = 1.0f - clamp01(exitP * 2.1f);
        const ImVec2 display = ImGui::GetIO().DisplaySize;

        if (!standaloneWindow && (display.x > kBannerWidth + 20.0f || display.y > kBannerHeight + 20.0f)) {
            ImGui::GetBackgroundDrawList()->AddRectFilled(
                ImVec2(0.0f, 0.0f), display, rgba(5, 7, 12, 0.56f * alpha));
        }

        const float scaleCard = 0.95f + 0.05f * enterP - 0.03f * exitP;
        const ImVec2 cardSize(
            standaloneWindow ? display.x : std::min(kBannerWidth, display.x - 32.0f) * scaleCard,
            standaloneWindow ? display.y : std::min(kBannerHeight, display.y - 32.0f) * scaleCard
        );
        const ImVec2 cardPos(
            (display.x - cardSize.x) * 0.5f,
            (display.y - cardSize.y) * 0.5f + (1.0f - enterP) * 12.0f
        );
        const float rounding = standaloneWindow ? 0.0f : 14.0f;

        // Subtle mouse-driven parallax offset for the artwork layer
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const float px = (mouse.x >= 0.0f) ? clamp01(mouse.x / std::max(1.0f, display.x)) - 0.5f : 0.0f;
        const float py = (mouse.y >= 0.0f) ? clamp01(mouse.y / std::max(1.0f, display.y)) - 0.5f : 0.0f;

        ImGui::SetNextWindowPos(cardPos);
        ImGui::SetNextWindowSize(cardSize);
        ImGui::SetNextWindowFocus();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, rounding);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("KieselSplashBanner", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNavFocus |
                     ImGuiWindowFlags_NoBackground);

        ImDrawList *draw = ImGui::GetWindowDrawList();
        const ImVec2 p0 = cardPos;
        const ImVec2 p1(cardPos.x + cardSize.x, cardPos.y + cardSize.y);

        // Multi-layered ambient shadow
        if (!standaloneWindow) {
            for (int i = 1; i <= 5; ++i) {
                const float spread = i * 5.5f;
                draw->AddRectFilled(
                    ImVec2(p0.x - spread, p0.y - spread * 0.4f + i * 3.5f),
                    ImVec2(p1.x + spread, p1.y + spread + i * 3.5f),
                    rgba(2, 4, 10, (0.24f / i) * alpha),
                    rounding + spread * 0.65f);
            }
        }

        draw->PushClipRect(p0, p1, true);

        // Deep obsidian base with multi-stop diagonal tint
        draw->AddRectFilledMultiColor(
            p0, p1,
            rgba(11, 13, 21, alpha), rgba(20, 23, 39, alpha),
            rgba(16, 14, 30, alpha), rgba(8, 10, 16, alpha));

        const ImVec2 artCenter(p0.x + cardSize.x * 0.69f - px * 10.0f,
                               p0.y + cardSize.y * 0.48f - py * 8.0f);
        const float since = t - kClose;
        const float pulse = since > 0.0f ? std::exp(-since * 3.4f) : 0.0f;

        // JetBrains-style tri-color mesh aura (cobalt + cyan + magenta-violet)
        softGlow(draw, ImVec2(artCenter.x - 45.0f, artCenter.y + 25.0f), 210.0f, 165.0f,
                 42, 104, 245, (0.24f * easeOut(t, 0.0f, 0.9f) + 0.28f * pulse) * alpha);
        softGlow(draw, ImVec2(p1.x - 35.0f, p0.y + 35.0f), 195.0f, 160.0f,
                 36, 215, 205, (0.18f + 0.20f * pulse) * alpha);
        softGlow(draw, ImVec2(p1.x - 65.0f, p1.y - 35.0f), 185.0f, 145.0f,
                 158, 76, 245, (0.17f + 0.18f * pulse) * alpha);

        // Signature JetBrains intersecting low-poly geometric shards & light beams
        const ImVec2 shardA[3] = {
            ImVec2(p0.x + cardSize.x * 0.42f, p0.y),
            ImVec2(p1.x, p0.y),
            ImVec2(p0.x + cardSize.x * 0.56f, p1.y)
        };
        const ImVec2 shardB[3] = {
            ImVec2(p0.x + cardSize.x * 0.58f, p0.y),
            ImVec2(p1.x, p0.y + cardSize.y * 0.35f),
            ImVec2(p0.x + cardSize.x * 0.36f, p1.y)
        };
        draw->AddTriangleFilled(shardA[0], shardA[1], shardA[2], rgba(70, 140, 255, 0.045f * alpha));
        draw->AddTriangleFilled(shardB[0], shardB[1], shardB[2], rgba(145, 95, 255, 0.045f * alpha));

        const ImU32 beamCol = rgba(165, 210, 255, 0.09f * alpha);
        draw->AddLine(shardA[0], shardA[2], beamCol, 1.0f);
        draw->AddLine(shardB[0], shardB[2], beamCol, 1.0f);

        // Rotating orbital schematic ring + tick marks around the emblem
        const float ringR = 114.0f;
        const float rot = t * 0.32f;
        draw->AddCircle(artCenter, ringR, rgba(140, 195, 255, 0.11f * alpha), 72, 1.0f);
        for (int k = 0; k < 12; ++k) {
            const float a = rot + kTau * k / 12.0f;
            const float inner = (k % 3 == 0) ? ringR - 7.0f : ringR - 3.5f;
            draw->AddLine(
                ImVec2(artCenter.x + std::cos(a) * inner, artCenter.y + std::sin(a) * inner),
                ImVec2(artCenter.x + std::cos(a) * (ringR + 3.5f), artCenter.y + std::sin(a) * (ringR + 3.5f)),
                rgba(165, 220, 255, ((k % 3 == 0) ? 0.28f : 0.12f) * alpha), 1.0f);
        }

        // Dual chromatic shockwaves on loop closure
        if (since > 0.0f && since < 1.15f) {
            const float w = easeOut(since, 0.0f, 1.15f);
            const float fade = (1.0f - w) * alpha;
            draw->AddEllipse(artCenter, ImVec2(94.0f + 145.0f * w, 40.0f + 92.0f * w),
                             rgba(120, 235, 235, fade * 0.65f), 0.0f, 72, 1.4f);
            draw->AddEllipse(artCenter, ImVec2(82.0f + 115.0f * w, 34.0f + 72.0f * w),
                             rgba(185, 130, 255, fade * 0.42f), 0.0f, 72, 2.2f);
        }

        // Multi-colored spark motes on closure
        if (since > 0.0f) {
            for (int i = 0; i < 44; ++i) {
                const float an = kTau * std::fmod(i * 0.618034f, 1.0f);
                const float v = std::fmod(i * 0.754877f, 1.0f);
                const float d = easeOut(since, 0.0f, 1.70f);
                const ImVec2 mp(artCenter.x + std::cos(an) * (72.0f + (36.0f + 108.0f * v) * d),
                                artCenter.y + std::sin(an) * (26.0f + (22.0f + 72.0f * v) * d) - 10.0f * v * since);
                const float mAlpha = clamp01(1.0f - since / 1.60f) * (0.45f + 0.45f * v) * alpha;
                int mr = 0, mg = 0, mb = 0;
                palette(v, mr, mg, mb);
                draw->AddCircleFilled(mp, 0.65f + 1.05f * v, rgba(mr, mg, mb, mAlpha), 8);
            }
        }

        // Hero Kiesel Infinity Emblem
        const float bump = since > 0.0f ? 0.052f * std::exp(-since * 5.8f) * std::sin(since * 15.0f) : 0.0f;
        infinity(draw, artCenter, 138.0f * (1.0f + bump), t, alpha);

        // --- Left Column: Product Identity ---
        const float leftX = p0.x + 38.0f;
        ImFont *face = font ? font : ImGui::GetFont();
        ImFont *uiFont = ImGui::GetFont();

        // Glassmorphic App Icon Tile with procedural vector infinity glyph
        const ImVec2 badgeP0(leftX, p0.y + 38.0f);
        const ImVec2 badgeP1(leftX + 38.0f, p0.y + 76.0f);
        draw->AddRectFilledMultiColor(
            badgeP0, badgeP1,
            rgba(52, 128, 255, alpha), rgba(45, 212, 210, alpha),
            rgba(135, 82, 240, alpha), rgba(38, 76, 200, alpha));
        draw->AddRect(badgeP0, badgeP1, rgba(255, 255, 255, 0.38f * alpha), 8.0f, 0, 1.0f);
        drawMiniIconGlyph(draw, ImVec2((badgeP0.x + badgeP1.x) * 0.5f, (badgeP0.y + badgeP1.y) * 0.5f),
                          12.5f, alpha);

        // Product Title
        leftAlignedText(draw, face, 38.0f, ImVec2(leftX, p0.y + 94.0f), 4.5f,
                        "KIESEL", 244, 247, 255, t, 0.22f, textAlpha);

        // Subtitle
        leftAlignedText(draw, uiFont, 14.5f, ImVec2(leftX, p0.y + 144.0f), 1.1f,
                        "Quartz Synchronous Workbench", 156, 178, 218, t, 0.50f, textAlpha);

        // Version pill tag (like JetBrains EAP / Build badge)
        const float pillAlpha = easeOut(t, 0.65f, 0.4f) * textAlpha;
        const ImVec2 verSize = uiFont->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, versionText);
        const ImVec2 pillP0(leftX, p0.y + 172.0f);
        const ImVec2 pillP1(leftX + verSize.x + 16.0f, p0.y + 193.0f);
        draw->AddRectFilled(pillP0, pillP1, rgba(95, 165, 255, 0.14f * pillAlpha), 4.0f);
        draw->AddRect(pillP0, pillP1, rgba(120, 195, 255, 0.32f * pillAlpha), 4.0f, 0, 1.0f);
        draw->AddText(uiFont, 12.0f, ImVec2(pillP0.x + 8.0f, pillP0.y + 4.0f),
                      rgba(175, 215, 255, pillAlpha), versionText);

        // Footer status + edge-to-edge chromatic progress bar
        const float progress = clamp01(t / kExit);
        const char *statusMsg = progress < 0.33f
                                    ? "Initializing Quartz compiler pipeline..."
                                    : progress < 0.68f
                                          ? "Synthesizing Averest state graph..."
                                          : "Launching synchronous workbench...";
        draw->AddText(uiFont, 12.5f, ImVec2(leftX, p1.y - 34.0f),
                      rgba(148, 168, 204, 0.88f * textAlpha), statusMsg);

        const float barH = 4.0f;
        const ImVec2 barP0(p0.x, p1.y - barH);
        const ImVec2 barFill(p0.x + cardSize.x * progress, p1.y);
        draw->AddRectFilled(barP0, p1, rgba(255, 255, 255, 0.06f * textAlpha));
        draw->AddRectFilledMultiColor(
            barP0, barFill,
            rgba(56, 130, 255, textAlpha), rgba(45, 226, 214, textAlpha),
            rgba(168, 92, 255, textAlpha), rgba(56, 130, 255, textAlpha));
        if (progress > 0.01f && textAlpha > 0.02f) {
            softGlow(draw, ImVec2(barFill.x, p1.y - barH * 0.5f), 32.0f, 10.0f, 175, 240, 255, 0.82f * textAlpha);
            draw->AddCircleFilled(ImVec2(barFill.x, p1.y - barH * 0.5f), 2.2f,
                                  rgba(255, 255, 255, textAlpha), 12);
        }

        draw->PopClipRect();

        // Crisp luminous outer border
        if (!standaloneWindow) {
            draw->AddRect(p0, p1, rgba(145, 205, 255, 0.28f * alpha), rounding, 0, 1.0f);
        }

        ImGui::End();
        ImGui::PopStyleVar(3);
        return true;
    }
} // namespace SplashScreen
