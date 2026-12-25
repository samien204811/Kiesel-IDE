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
    namespace detail {
        constexpr float kDrawStart = 0.20f, kClose = 1.50f;
        constexpr float kExit = 2.70f, kDuration = 3.20f;
        constexpr float kTau = 6.2831853f;
        constexpr int kN = 256;
        constexpr float kSpan = 0.64f;

        inline float clamp01(float x) { return ImClamp(x, 0.0f, 1.0f); }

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
                    const float an = kTau * i / n; // NOLINT(*-narrowing-conversions)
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

        // One cross-section of the ribbon: center, unit normal, half width, color
        struct Node {
            ImVec2 p, n;
            float w{};
            int r{}, g{}, b{};
        };

        // A smooth mesh between two nodes. Offsets are in half widths (-1 to 1).
        inline void band(ImDrawList *dl, const Node &a, const Node &b, float lo, float hi,
                         float grow, ImU32 ca, ImU32 cb) {
            const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
            const auto edge = [](const Node &q, float off, float extra) {
                const float d = q.w * off + extra;
                return ImVec2(q.p.x + q.n.x * d, q.p.y + q.n.y * d);
            };
            const ImU32 za = ca & ~IM_COL32_A_MASK, zb = cb & ~IM_COL32_A_MASK;
            constexpr float aa = 1.2f; // soft edge in pixels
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

        // The Kiesel infinity symbol, built from the app's own strand geometry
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

            const float lap = std::max(0.0f, t - kClose) * 0.55f;
            static std::array<Node, total> nodes;
            for (int i = 0; i < total; ++i) {
                const ImVec2 q = raw(i), prev = raw(i - 3), next = raw(i + 3);
                ImVec2 d(next.x - prev.x, next.y - prev.y);
                const float len = std::max(1e-6f, std::sqrt(d.x * d.x + d.y * d.y));
                const float u = static_cast<float>(i) / total;
                const float k = 0.5f + 0.5f * std::sin(kTau * u);
                float g = std::fmod(u - lap + 10.0f, 0.5f);
                g = std::min(g, 0.5f - g) / 0.035f;
                const float shine = t > kClose ? std::exp(-g * g) * 0.88f : 0.0f;
                const auto mix = [&](float a, float b) {
                    const float c = a + (b - a) * k;
                    return static_cast<int>(c + (255.0f - c) * shine);
                };
                nodes[i] = {
                    ImVec2(center.x + q.x * unit, center.y + q.y * unit),
                    ImVec2(-d.y / len, d.x / len),
                    ::detail::ribbonWidth(q.x, kSpan, 0.040f, 0.078f) * unit,
                    mix(52, 150), mix(100, 214), mix(232, 255)
                };
            }

            // Soft bloom under the ribbon
            for (int i = 0; i < drawn; i += 16) {
                softGlow(dl, nodes[i].p, nodes[i].w * 3.8f, nodes[i].w * 3.8f, 58, 116, 255, 0.095f * alpha);
            }

            const auto segment = [&](int i) {
                const Node &a = nodes[i], &b = nodes[(i + 1) % total];
                const ImU32 ca = rgba(a.r, a.g, a.b, alpha), cb = rgba(b.r, b.g, b.b, alpha);
                band(dl, a, b, -1.0f, 1.0f, 0.0f, ca, cb);
                band(dl, a, b, -0.55f, -0.15f, 0.0f,
                     rgba(225, 242, 255, 0.30f * alpha),
                     rgba(225, 242, 255, 0.30f * alpha));
            };
            const int last = reveal >= 1.0f ? total : drawn - 1;
            for (int i = 0; i < std::min(last, kN); ++i) segment(i);

            // Weave: strand B passes over A with a shadow gap
            const int overEnd = std::min(last, total);
            for (int i = kN; i < overEnd; ++i) {
                const auto &q = strandB[static_cast<size_t>(i - kN)];
                if (std::fabs(q.x) > 0.2f * kSpan) continue;
                const ImU32 gap = rgba(10, 12, 20, alpha);
                band(dl, nodes[i], nodes[(i + 1) % total], -1.0f, 1.0f, 0.024f * unit, gap, gap);
            }
            for (int i = kN; i < overEnd; ++i) segment(i);

            // Pen tip while drawing
            if (reveal < 1.0f) {
                const int endIdx = std::max(0, drawn - 1);
                for (const Node *e: {&nodes[0], &nodes[endIdx]}) {
                    dl->AddCircleFilled(e->p, e->w, rgba(e->r, e->g, e->b, alpha), 32);
                }
                const Node &head = nodes[endIdx];
                softGlow(dl, head.p, head.w * 6.2f, head.w * 6.2f, 110, 175, 255, 0.78f * alpha);
                softGlow(dl, head.p, head.w * 11.5f, head.w * 0.7f, 185, 226, 255, 0.85f * alpha);
                dl->AddCircleFilled(head.p, head.w * 0.62f, rgba(255, 255, 255, alpha), 24);
            }
        }

        inline void centred(ImDrawList *dl, ImFont *font, float size, ImVec2 pos, float spacing,
                            const char *text, int r, int g, int b, float t, float start, float alpha) {
            if (alpha <= 0.003f) return;
            float width = -spacing;
            for (const char *c = text; *c; ++c) {
                width += font->CalcTextSizeA(size, FLT_MAX, 0.0f, c, c + 1).x + spacing;
            }
            float x = pos.x - width * 0.5f;
            const float sweep = pos.x - width + easeInOut(t, start + 0.2f, 0.9f) * width * 2.0f;
            for (int i = 0; text[i]; ++i) {
                const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text + i, text + i + 1).x;
                const float in = easeOut(t, start + i * 0.035f, 0.5f); // NOLINT(*-narrowing-conversions)
                const float d = (x + w * 0.5f - sweep) / std::max(1.0f, size);
                const float shine = std::exp(-d * d);
                const auto lift = [&](int c) { return c + static_cast<int>((255 - c) * shine); }; // NOLINT(*-narrowing-conversions)
                dl->AddText(font, size, ImVec2(x, pos.y + (1.0f - in) * size * 0.3f),
                            rgba(lift(r), lift(g), lift(b), in * alpha), text + i, text + i + 1);
                x += w + spacing;
            }
        }
    } // namespace detail

    namespace audio {
        // Iconic hardware-style boot signature: warm sub-pulse, fifth/octave quartz bells,
        // subtle stereo-like harmonic shimmer, and a clean close-chord resolution (macOS).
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
                        const double t = (i - i0) / kSampleRate; // NOLINT(*-narrowing-conversions)
                        const double rel = std::min(1.0, (dur - t) / 0.14);
                        const double env = std::min(1.0, t / std::max(0.001, attack))
                                           * std::exp(-t * decay) * rel;
                        const double s1 = std::sin(kTwoPi * freq * t);
                        const double s2 = std::sin(kTwoPi * freq * detune * t);
                        samples[i] += static_cast<float>(amp * env * (0.72 * s1 + 0.28 * s2));
                    }
                };

                // Glassy quartz struck-bell voice (inharmonic upper partials for unmistakable identity)
                const auto quartzBell = [&](double start, double freq, double amp, double decay) {
                    const double dur = std::min(1.9, kDuration - start);
                    addPartial(start, dur, freq, amp * 0.85, 0.004, decay, 1.0018);
                    addPartial(start, dur, freq * 2.0, amp * 0.26, 0.002, decay * 2.1, 0.9985);
                    addPartial(start, dur, freq * 2.756, amp * 0.14, 0.0015, decay * 3.8, 1.0);
                    addPartial(start, dur, freq * 4.07, amp * 0.06, 0.001, decay * 5.2, 1.0);
                };

                // 1. Quiet bed while the pen draws (D2 fifth drone)
                addPartial(0.15, 2.20, 73.42, 0.045, 0.95, 0.45, 1.002);
                addPartial(0.20, 2.10, 146.83, 0.025, 1.10, 0.65, 0.999);

                // 2. Signature 3-note motif leading into the loop closure (A4 -> D5 -> A5)
                quartzBell(0.58, 440.00, 0.075, 3.6);
                quartzBell(0.98, 587.33, 0.090, 3.4);
                quartzBell(1.50, 880.00, 0.145, 1.85);

                // 3. Tactile sub-thump + airy transient on closure (t = 1.50s)
                {
                    constexpr auto i0 = static_cast<size_t>(1.50 * kSampleRate);
                    constexpr auto i1 = std::min(totalFrames, static_cast<size_t>(2.45 * kSampleRate));
                    double phase = 0.0;
                    for (size_t i = i0; i < i1; ++i) {
                        const double t = (i - i0) / kSampleRate; // NOLINT(*-narrowing-conversions)
                        const double f = 55.0 + 78.0 * std::exp(-t * 14.0);
                        phase += kTwoPi * f / kSampleRate;
                        const double env = std::exp(-t * 5.2);
                        samples[i] += static_cast<float>(0.18 * env * std::sin(phase));
                    }
                }

                // 4. Shimmering fifth/ninth resolution chord
                addPartial(1.50, 1.65, 293.66, 0.055, 0.02, 1.35, 1.0012); // D4
                addPartial(1.52, 1.60, 440.00, 0.045, 0.02, 1.55, 0.9990); // A4
                addPartial(1.54, 1.55, 659.25, 0.035, 0.02, 1.85, 1.0020); // E5
                addPartial(1.58, 1.45, 1174.66, 0.028, 0.01, 2.60, 1.0008); // D6

                // 5. Crisp tape-style ping-pong echo (single tap + damped second tap)
                constexpr auto tap1 = static_cast<size_t>(0.17 * kSampleRate);
                constexpr auto tap2 = static_cast<size_t>(0.34 * kSampleRate);
                for (size_t i = tap2; i < totalFrames; ++i) {
                    samples[i] += samples[i - tap1] * 0.16f + samples[i - tap2] * 0.06f;
                }

                // Soft limiter / normalize with smooth end fade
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

    inline bool render(ImFont *font) {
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

        const float exitP = clamp01((t - kExit) / (kDuration - kExit));
        const float alpha = 1.0f - easeInOut(t, kExit, kDuration - kExit);
        const float textAlpha = 1.0f - clamp01(exitP * 2.0f);
        const ImVec2 display = ImGui::GetIO().DisplaySize;

        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(display);
        ImGui::SetNextWindowFocus();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("KieselSplash", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNavFocus |
                     ImGuiWindowFlags_NoBackground);

        ImDrawList *draw = ImGui::GetWindowDrawList();
        const float cx = display.x * 0.5f, cy = display.y * 0.5f;
        const float s = ImClamp(ImMin(display.x / 900.0f, display.y / 640.0f), 0.7f, 1.8f);

        // Deep slate radial vignette + subtle backdrop
        draw->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), display,
                                      rgba(13, 15, 22, alpha), rgba(17, 20, 30, alpha),
                                      rgba(9, 11, 16, alpha), rgba(11, 13, 20, alpha));

        const ImVec2 mark(cx, cy - 52.0f * s);
        const float since = t - kClose;
        const float pulse = since > 0.0f ? std::exp(-since * 3.5f) : 0.0f;

        // Ambient studio glow + subtle radial depth wash
        softGlow(draw, mark, 440.0f * s, 250.0f * s, 46, 78, 172,
                 (0.10f * easeOut(t, 0.0f, 1.2f) + 0.22f * pulse) * alpha);
        softGlow(draw, mark, 210.0f * s, 115.0f * s, 115, 185, 255,
                 (0.07f + 0.18f * pulse) * alpha);

        // Hairline corner frame + center reticule ticks
        const float open = 1.0f + 0.14f * (1.0f - easeOut(t, 0.1f, 1.4f)) + 0.05f * exitP;
        const float halfW = 205.0f * s * open, halfH = 122.0f * s * open, tick = 12.0f * s;
        const ImU32 hair = rgba(155, 180, 224, 0.30f * easeOut(t, 0.1f, 0.8f) * alpha);
        for (float dx: {-1.0f, 1.0f}) {
            for (float dy: {-1.0f, 1.0f}) {
                const ImVec2 c(mark.x + dx * halfW, mark.y + dy * halfH);
                draw->AddLine(c, ImVec2(c.x - dx * tick, c.y), hair, 1.0f);
                draw->AddLine(c, ImVec2(c.x, c.y - dy * tick), hair, 1.0f);
            }
        }
        draw->AddLine(ImVec2(mark.x - 7.0f * s, mark.y), ImVec2(mark.x + 7.0f * s, mark.y),
                      rgba(170, 200, 245, 0.18f * alpha), 1.0f);
        draw->AddLine(ImVec2(mark.x, mark.y - 7.0f * s), ImVec2(mark.x, mark.y + 7.0f * s),
                      rgba(170, 200, 245, 0.18f * alpha), 1.0f);

        // Dual-layered closure ring (inner crisp, outer soft)
        if (since > 0.0f && since < 1.1f) {
            const float w = easeOut(since, 0.0f, 1.1f);
            const float fade = (1.0f - w) * alpha;
            draw->AddEllipse(mark, ImVec2((168.0f + 275.0f * w) * s, (68.0f + 188.0f * w) * s),
                             rgba(155, 202, 255, fade * 0.62f), 0.0f, 96, 1.35f);
            draw->AddEllipse(mark, ImVec2((154.0f + 225.0f * w) * s, (60.0f + 150.0f * w) * s),
                             rgba(110, 165, 255, fade * 0.28f), 0.0f, 96, 2.4f);
        }

        // Fine motes released on closure with gentle drift
        if (since > 0.0f) {
            for (int i = 0; i < 56; ++i) {
                const float an = kTau * std::fmod(i * 0.618034f, 1.0f); // NOLINT(*-narrowing-conversions)
                const float v = std::fmod(i * 0.754877f, 1.0f); // NOLINT(*-narrowing-conversions)
                const float d = easeOut(since, 0.0f, 1.75f);
                const float driftY = -12.0f * v * since;
                const ImVec2 p(mark.x + std::cos(an) * (150.0f + (62.0f + 180.0f * v) * d) * s,
                               mark.y + std::sin(an) * (45.0f + (42.0f + 125.0f * v) * d) * s + driftY * s);
                const float mAlpha = clamp01(1.0f - since / 1.65f) * (0.45f + 0.45f * v) * alpha;
                draw->AddCircleFilled(p, (0.65f + 1.15f * v) * s, rgba(186, 218, 255, mAlpha), 8);
            }
        }

        const float bump = since > 0.0f ? 0.048f * std::exp(-since * 6.0f) * std::sin(since * 14.0f) : 0.0f;
        const float scale = 1.0f + bump + 0.10f * exitP * exitP;
        infinity(draw, mark, 232.0f * s * scale, t, alpha);

        ImFont *face = font ? font : ImGui::GetFont();
        centred(draw, face, 46.0f * s, ImVec2(cx, cy + 90.0f * s), 17.0f * s, "KIESEL",
                228, 236, 250, t, 1.30f, textAlpha);
        centred(draw, ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(cx, cy + 154.0f * s), 3.0f * s,
                "QUARTZ SYNCHRONOUS WORKBENCH", 128, 149, 188, t, 1.55f, textAlpha);

        // Progress rule growing from center with subtle tip glow
        const float half = 90.0f * s * clamp01(t / kExit), y = cy + 192.0f * s;
        draw->AddLine(ImVec2(cx - 90.0f * s, y), ImVec2(cx + 90.0f * s, y),
                      rgba(145, 160, 182, 0.15f * textAlpha), 1.0f);
        draw->AddLine(ImVec2(cx - half, y), ImVec2(cx + half, y),
                      rgba(128, 188, 255, 0.92f * textAlpha), 1.6f);
        if (half > 2.0f && textAlpha > 0.02f) {
            softGlow(draw, ImVec2(cx + half, y), 18.0f * s, 6.0f * s, 165, 215, 255, 0.45f * textAlpha);
            softGlow(draw, ImVec2(cx - half, y), 18.0f * s, 6.0f * s, 165, 215, 255, 0.45f * textAlpha);
        }

        const char *hint = "Esc or click to continue";
        const ImVec2 hintSize = ImGui::CalcTextSize(hint);
        draw->AddText(ImVec2(display.x - hintSize.x - 20.0f, display.y - hintSize.y - 16.0f),
                      rgba(138, 150, 168, 0.42f * easeOut(t, 0.6f, 0.5f) * textAlpha), hint);

        ImGui::End();
        ImGui::PopStyleVar(3);
        return true;
    }
} // namespace SplashScreen
