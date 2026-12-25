#pragma once

#include "imgui.h"
#include <algorithm>
#include <cmath>

// Subtle editor feedback: tiny caret ticks, gentle flow line, quiet save sweep.
class EditorFx {
public:
    bool enabled = true;

    void typed(ImVec2 caret) {
        if (!enabled) return;
        energy = std::min(1.0f, energy + 0.06f);
        const ImVec2 origin(caret.x, caret.y + ImGui::GetTextLineHeight() * 0.5f);
        spawnTick(origin, -0.45f);
        spawnTick(origin, -2.69f);
    }

    void saved() { savedAt = ImGui::GetTime(); }

    void draw(ImVec2 min, ImVec2 max) {
        const float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
        energy = std::max(0.0f, energy - dt * 0.65f);
        if (!enabled || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) return;

        ImDrawList *dl = ImGui::GetForegroundDrawList();
        dl->PushClipRect(min, max, true);

        for (Tick &t: ticks) {
            if (t.life <= 0.0f) continue;
            t.life -= dt * 4.5f;
            t.pos.x += t.vel.x * dt;
            t.pos.y += t.vel.y * dt;
            const float a = std::max(t.life, 0.0f) * 0.45f;
            dl->AddLine(t.pos, ImVec2(t.pos.x - t.vel.x * 0.03f, t.pos.y - t.vel.y * 0.03f),
                        IM_COL32(95, 160, 250, static_cast<int>(255.0f * a)), 1.4f);
        }

        if (energy > 0.02f) {
            const float mid = (min.x + max.x) * 0.5f;
            const float half = (max.x - min.x) * 0.35f * energy;
            const ImU32 lit = IM_COL32(82, 152, 255, static_cast<int>(130.0f * energy));
            constexpr ImU32 clear = IM_COL32(82, 152, 255, 0);
            dl->AddRectFilledMultiColor(ImVec2(mid - half, min.y), ImVec2(mid, min.y + 1.5f),
                                        clear, lit, lit, clear);
            dl->AddRectFilledMultiColor(ImVec2(mid, min.y), ImVec2(mid + half, min.y + 1.5f),
                                        lit, clear, clear, lit);
        }

        const float t = static_cast<float>(ImGui::GetTime() - savedAt) / 0.35f;
        if (t >= 0.0f && t < 1.0f) {
            constexpr float band = 110.0f;
            const float x = min.x - band + (max.x - min.x + band) * t;
            constexpr ImU32 clear = IM_COL32(66, 214, 152, 0);
            constexpr ImU32 lit = IM_COL32(66, 214, 152, 26);
            dl->AddRectFilledMultiColor(ImVec2(x, min.y), ImVec2(x + band, max.y),
                                        clear, lit, lit, clear);
        }

        dl->PopClipRect();
    }

    static void position(ImDrawList *dl, ImVec2 barMin, float width, int line, int total) {
        const float ratio = total > 1 ? static_cast<float>(line) / static_cast<float>(total - 1) : 0.0f;
        const float clamped = std::clamp(ratio, 0.0f, 1.0f);
        dl->AddRectFilled(barMin, ImVec2(barMin.x + width * clamped, barMin.y + 1.5f),
                          IM_COL32(82, 152, 255, 165));
    }

private:
    struct Tick {
        ImVec2 pos, vel;
        float life = 0.0f;
    };

    Tick ticks[32];
    int next = 0;
    float energy = 0.0f;
    double savedAt = -10.0;

    void spawnTick(ImVec2 at, float angle) {
        constexpr float speed = 42.0f;
        ticks[next++ % 32] = {
            at,
            ImVec2(std::cos(angle) * speed, std::sin(angle) * speed),
            1.0f,
        };
        next %= 32;
    }
};
