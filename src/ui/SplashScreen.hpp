#pragma once

#include "AppIcon.hpp" // your logo header
#include "imgui.h"
#include "imgui_internal.h"

#include <cfloat>
#include <cmath>

#if defined(__APPLE__)
#include <AudioToolbox/AudioToolbox.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#include <vector>
#endif

namespace SplashScreen {
    namespace detail {
        inline float ease(float t, float start, float length) {
            const float x = 1.0f - ImClamp((t - start) / length, 0.0f, 1.0f);
            return 1.0f - x * x * x;
        }

        inline ImU32 rgba(int r, int g, int b, float a) {
            return IM_COL32(r, g, b, static_cast<int>(255.0f * ImClamp(a, 0.0f, 1.0f)));
        }

        // Centred, spaced text with an optional light sweep
        inline void tracked(ImDrawList *draw, ImFont *font, float size, ImVec2 pos, float spacing,
                            const char *text, int r, int g, int b, float a, float sweepX) {
            float width = -spacing;
            for (const char *c = text; *c; ++c)
                width += font->CalcTextSizeA(size, FLT_MAX, 0.0f, c, c + 1).x + spacing;
            float x = pos.x - width * 0.5f;
            for (const char *c = text; *c; ++c) {
                const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, c, c + 1).x;
                const float d = (x + w * 0.5f - sweepX) / (size * 0.9f);
                const float shine = std::exp(-d * d);
                draw->AddText(font, size, ImVec2(x, pos.y),
                              rgba(r + int((255 - r) * shine), g + int((255 - g) * shine),
                                   b + int((255 - b) * shine), a), c, c + 1);
                x += w + spacing;
            }
        }
    }

    namespace audio {
        inline void playBootJingle() {
#if defined(__APPLE__)
            std::thread([]() {
                constexpr double kSampleRate = 44100.0;
                constexpr double kDuration = 3.5;
                constexpr double kTwoPi = 6.28318530717958647692;
                const auto totalFrames = static_cast<size_t>(kSampleRate * kDuration);
                std::vector<float> samples(totalFrames, 0.0f);

                // Adds one voice; phase starts at zero so there are no clicks
                const auto voice = [&](double start, double dur, double freq, double amp,
                                       double attack, double decay) {
                    const auto i0 = static_cast<size_t>(start * kSampleRate);
                    const size_t i1 = std::min(totalFrames, static_cast<size_t>((start + dur) * kSampleRate));
                    for (size_t i = i0; i < i1; ++i) {
                        const double t = (i - i0) / kSampleRate;
                        const double env = std::min(1.0, t / attack) * std::exp(-t * decay)
                                           - std::min(1.0, (dur - t) / 0.05);
                        samples[i] += static_cast<float>(amp * env * std::sin(kTwoPi * freq * t));
                    }
                };

                // Glassy "quartz" bell: the upper partials die faster than the body
                const auto bell = [&](double start, double freq, double amp, double decay) {
                    const double dur = std::min(2.0, kDuration - start);
                    voice(start, dur, freq, amp, 0.006, decay);
                    voice(start, dur, freq * 2.0, amp * 0.30, 0.004, decay * 2.0);
                    voice(start, dur, freq * 2.76, amp * 0.18, 0.002, decay * 4.0);
                    voice(start, dur, freq * 1.003, amp * 0.45, 0.010, decay); // shimmer
                };

                // Swell while the ribbon traces
                voice(0.05, 1.30, 146.83, 0.07, 0.90, 0.3); // D3
                voice(0.30, 1.05, 220.00, 0.05, 0.75, 0.3); // A3

                // The hook: short, short, LONG
                bell(0.77, 440.00, 0.10, 6.0); // A4
                bell(1.01, 587.33, 0.12, 6.0); // D5
                bell(1.25, 880.00, 0.17, 1.9); // A5, lands on the lock-in

                // Impact and warm chord under the long note
                voice(1.25, 0.80, 73.42, 0.22, 0.008, 5.0); // D2 thump
                voice(1.25, 2.20, 293.66, 0.06, 0.03, 1.2); // D4
                voice(1.25, 2.20, 369.99, 0.05, 0.03, 1.2); // F#4
                voice(1.25, 2.20, 659.25, 0.03, 0.03, 1.2); // E5

                // Answer on the light sweep
                bell(2.08, 1174.66, 0.07, 3.0); // D6
                bell(2.20, 1318.51, 0.05, 3.0); // E6
                bell(2.32, 1479.98, 0.045, 2.4); // F#6

                // Echo for space
                const auto delay = static_cast<size_t>(0.19 * kSampleRate);
                for (size_t i = delay; i < totalFrames; ++i)
                    samples[i] += samples[i - delay] * 0.22f;

                // Normalise, then fade the tail
                float peak = 0.0f;
                for (float v: samples) peak = std::max(peak, std::fabs(v));
                const float gain = peak > 0.0f ? 0.6f / peak : 0.0f;
                const auto fade = static_cast<size_t>(0.4 * kSampleRate);
                for (size_t i = 0; i < totalFrames; ++i)
                    samples[i] *= gain * std::min(1.0f, static_cast<float>(totalFrames - i) / fade);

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
                    auto *out = static_cast<float *>(inBuffer->mAudioData);

                    if (n == 0) {
                        if (!c->done.exchange(true))
                            AudioQueueStop(inAQ, false);
                        return;
                    }
                    std::memcpy(out, c->data + c->cursor, n * sizeof(float));
                    c->cursor += n;
                    inBuffer->mAudioDataByteSize = static_cast<UInt32>(n * sizeof(float));
                    AudioQueueEnqueueBuffer(inAQ, inBuffer, 0, nullptr);
                };

                if (AudioQueueNewOutput(&fmt, cb, &ctx, nullptr, nullptr, 0, &queue) != noErr)
                    return;

                constexpr UInt32 kBufFrames = 2048;
                AudioQueueBufferRef bufs[3]{};
                for (auto &buf: bufs) {
                    if (AudioQueueAllocateBuffer(queue, kBufFrames * sizeof(float), &buf) == noErr)
                        cb(&ctx, queue, buf);
                }

                if (AudioQueueStart(queue, nullptr) == noErr) {
                    while (!ctx.done)
                        std::this_thread::sleep_for(std::chrono::milliseconds(20));
                    std::this_thread::sleep_for(std::chrono::milliseconds(250));
                }
                AudioQueueDispose(queue, true);
            }).detach();
#endif
        }
    }

    // Pass a font loaded at a large size (about 64 px) for crisp lettering
    inline bool render(ImFont *font) {
        using detail::ease;
        using detail::rgba;

        static const double startTime = ImGui::GetTime();
        static const bool jingleStarted = []() {
            audio::playBootJingle();
            return true;
        }();
        (void) jingleStarted;
        constexpr float duration = 3.6f;
        const auto t = static_cast<float>(ImGui::GetTime() - startTime);
        const float out = ImClamp((duration - t) / 0.35f, 0.0f, 1.0f);
        const ImVec2 display = ImGui::GetIO().DisplaySize;

        // Swatch from earlier: #17191C (dark slate/charcoal)
        constexpr int kBgR = 23, kBgG = 25, kBgB = 28;

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(display);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(kBgR, kBgG, kBgB, 255));
        ImGui::Begin("KieselSplash", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNavFocus);

        ImDrawList *draw = ImGui::GetWindowDrawList();
        const float s = ImClamp(ImMin(display.x / 720.0f, display.y / 520.0f), 0.6f, 1.6f);
        const float cx = display.x * 0.5f;
        const float cy = display.y * 0.5f;
        const ImVec2 core(cx, cy - 75.0f * s);

        // Multi-color slate-to-indigo wash anchored on #17191C
        draw->AddRectFilledMultiColor(ImVec2(0, 0), display,
                                      IM_COL32(kBgR, kBgG, kBgB, 255),
                                      IM_COL32(28, 34, 52, 255),
                                      IM_COL32(34, 44, 72, 255),
                                      IM_COL32(kBgR, kBgG, kBgB, 255));

        // Ambient twinkling micro-stars in the background
        for (int i = 0; i < 36; ++i) {
            const float seed = std::fmod(i * 0.618034f, 1.0f);
            const float sx = std::fmod(seed * 1973.0f, display.x);
            const float sy = std::fmod(seed * 1301.0f, display.y);
            const float tw = 0.35f + 0.65f * (0.5f + 0.5f * std::sin(t * 2.2f + i * 1.7f));
            draw->AddCircleFilled(ImVec2(sx, sy), (0.8f + seed * 1.4f) * s,
                                  rgba(175, 205, 255, 0.25f * tw * out));
        }

        // Breathing royal-blue glow
        const float glow = ease(t, 0.0f, 1.4f) * out * (1.0f + 0.08f * std::sin(t * 3.0f));
        for (int i = 30; i > 0; --i)
            draw->AddCircleFilled(core, 8.0f * i * s, rgba(65, 105, 225, 0.016f * glow), 64);

        // Shards spiral inwards and vanish into the crystal
        for (int i = 0; i < 90; ++i) {
            const float seed = std::fmod(i * 0.618034f, 1.0f);
            const float k = ease(t, seed * 0.5f, 1.2f);
            const float radius = (60.0f + (1.0f - k) * (260.0f + 260.0f * seed)) * s;
            const float angle = i * 2.39996f + k * 2.2f;
            const ImVec2 p(core.x + std::cos(angle) * radius, core.y + std::sin(angle) * radius);
            const ImVec2 tail(core.x + std::cos(angle - 0.09f) * (radius + 14.0f * s * (1.0f - k)),
                              core.y + std::sin(angle - 0.09f) * (radius + 14.0f * s * (1.0f - k)));
            const float a = (1.0f - k * k) * ImClamp(t * 3.0f, 0.0f, 1.0f) * out;
            draw->AddLine(tail, p, rgba(120, 165, 255, a), 1.5f * s);
        }

        // Shockwave + crisp lock-in flash at t = 1.25s
        const float wave = ease(t, 1.25f, 0.9f);
        if (t > 1.25f) {
            draw->AddCircle(core, (50.0f + 280.0f * wave) * s,
                            rgba(130, 175, 255, (1.0f - wave) * out), 96, 2.0f * s);
            const float flash = std::max(0.0f, 1.0f - (t - 1.25f) / 0.22f);
            if (flash > 0.0f)
                draw->AddCircleFilled(core, 95.0f * s * (1.0f + (1.0f - flash) * 0.6f),
                                      rgba(195, 220, 255, flash * 0.26f * out), 48);
        }

        // Infinity ribbon traces itself
        constexpr int kN = 256;
        constexpr float kSpan = 0.64f;
        static const auto strandA = ::detail::buildStrand(0, kN, kSpan, 1.35f);
        static const auto strandB = ::detail::buildStrand(1, kN, kSpan, 1.35f);

        const float unit = 170.0f * s;
        const int drawn = static_cast<int>(ease(t, 0.35f, 1.3f) * 2 * kN);
        const float sweep = -0.9f + (t - 1.7f) * 1.5f;

        const auto ribbon = [&](int which, bool halo) {
            const auto &pts = which == 0 ? strandA : strandB;
            const int n = ImClamp(drawn - which * kN, 0, kN);
            for (int i = 0; i < n; ++i) {
                const auto &q = pts[static_cast<size_t>(i)];
                if (halo && std::fabs(q.x) > 0.2f * kSpan)
                    continue;
                const ImVec2 p(core.x + q.x * unit, core.y + q.y * unit);
                const float w = ::detail::ribbonWidth(q.x, kSpan, 0.040f, 0.078f) * unit;
                if (halo) {
                    draw->AddCircleFilled(p, w + 0.028f * unit, rgba(kBgR, kBgG, kBgB + 12, out), 20);
                    continue;
                }
                const float T = 0.5f * which + 0.5f * i / kN;
                const float k = 0.5f + 0.5f * std::sin(6.2831853f * T);
                const float d = (q.x - sweep) / 0.13f;
                const float shine = std::exp(-d * d) * 0.85f;
                const auto mix = [&](float a, float b) {
                    const float c = a + (b - a) * k;
                    return static_cast<int>(c + (255.0f - c) * shine);
                };
                draw->AddCircleFilled(p, w, rgba(mix(65, 158), mix(105, 199), mix(225, 255), out), 20);
            }
        };
        ribbon(0, false);
        ribbon(1, true);
        ribbon(1, false);

        ImFont *face = font ? font : ImGui::GetFont();
        const float a = ease(t, 1.35f, 0.7f);
        const float textSweep = cx + (t - 2.1f) * 420.0f * s;
        detail::tracked(draw, face, 58.0f * s, ImVec2(cx, cy + (28.0f + (1 - a) * 14.0f) * s),
                        (14.0f + (1 - a) * 18.0f) * s, "KIESEL", 205, 222, 255, a * out, textSweep);
        detail::tracked(draw, ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(cx, cy + 104.0f * s),
                        3.0f * s, "QUARTZ DEVELOPMENT ENVIRONMENT", 125, 160, 245,
                        ease(t, 1.7f, 0.7f) * out, -10000.0f);

        const float progress = ImClamp(t / (duration - 0.35f), 0.0f, 1.0f);
        const float half = 110.0f * s, y = cy + 152.0f * s;
        const ImVec2 head(cx - half + 2.0f * half * progress, y);
        draw->AddLine(ImVec2(cx - half, y), ImVec2(cx + half, y), rgba(65, 105, 225, 0.24f * out), 2.0f);
        draw->AddLine(ImVec2(cx - half, y), head, rgba(95, 155, 255, out), 2.5f);
        for (int i = 4; i > 0; --i)
            draw->AddCircleFilled(head, i * 2.2f * s, rgba(165, 205, 255, 0.20f * out));

        char pct[16];
        std::snprintf(pct, sizeof(pct), "%d%%", static_cast<int>(progress * 100.0f));
        const ImVec2 pctSz = ImGui::CalcTextSize(pct);
        draw->AddText(ImVec2(cx - pctSz.x * 0.5f, y + 12.0f * s),
                      rgba(155, 180, 230, 0.75f * out), pct);

        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);

        return t < duration;
    }
}
