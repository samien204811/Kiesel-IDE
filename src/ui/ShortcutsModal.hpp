#pragma once

#include "imgui.h"
#include <algorithm>
#include <array>

class ShortcutsModal {
public:
    struct State {
        bool open = false;
    };

    static void handleShortcuts(State &st) {
        ImGuiIO &io = ImGui::GetIO();
        const bool cmd = io.KeyCtrl || io.KeySuper;

        const bool pressF1 = ImGui::IsKeyPressed(ImGuiKey_F1, false);
        const bool pressCmdSlash = cmd && (ImGui::IsKeyPressed(ImGuiKey_Slash, false)
                                           || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Slash, false)));

        if (pressF1 || pressCmdSlash) {
            st.open = !st.open;
        } else if (st.open && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            st.open = false;
        }
    }

    static void render(State &st) {
        if (!st.open)
            return;

        struct Row {
            const char *action;
            const char *keys;
        };

        static constexpr std::array<Row, 6> kLeft = {
            {
                {"Command Palette (Files)", "Cmd+K"},
                {"Command Palette (Actions)", "Cmd+Shift+P"},
                {"Find & Replace", "Cmd+F"},
                {"Save File", "Cmd+S"},
                {"Select All", "Cmd+A"},
                {"Shortcuts Cheat Sheet", "F1 / Cmd+?"}
            }
        };

        static constexpr std::array<Row, 6> kRight = {
            {
                {"Run Quartz Simulation", "F5"},
                {"Toggle Live X-Ray", "Status Pill"},
                {"Scrub Trace Steps", "t=1..10 Slider"},
                {"Jump Waveform Tick", "Click Lane"},
                {"Autocomplete Accept", "Enter"},
                {"Dismiss Overlay", "Esc"}
            }
        };

        ImGuiIO &io = ImGui::GetIO();
        const ImGuiViewport *vp = ImGui::GetMainViewport();
        ImDrawList *fg = ImGui::GetForegroundDrawList();

        fg->AddRectFilled(vp->Pos,
                          ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y),
                          IM_COL32(5, 9, 18, 145));

        const float cardW = std::min(680.0f, vp->Size.x - 48.0f);
        constexpr float cardH = 330.0f;
        const ImVec2 p0(vp->Pos.x + (vp->Size.x - cardW) * 0.5f,
                        vp->Pos.y + (vp->Size.y - cardH) * 0.5f);
        const ImVec2 p1(p0.x + cardW, p0.y + cardH);

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            const ImVec2 mp = io.MousePos;
            if (mp.x < p0.x || mp.x > p1.x || mp.y < p0.y || mp.y > p1.y) {
                st.open = false;
                return;
            }
        }

        // Soft shadow + glass card + royal-blue border
        for (int k = 6; k >= 1; --k) {
            const float pad = static_cast<float>(k) * 2.2f;
            fg->AddRectFilled(ImVec2(p0.x - pad, p0.y - pad + 4.0f),
                              ImVec2(p1.x + pad, p1.y + pad + 4.0f),
                              IM_COL32(0, 0, 0, 18),
                              12.0f + pad);
        }
        fg->AddRectFilled(p0, p1, IM_COL32(18, 24, 42, 238), 12.0f);
        fg->AddRect(p0, p1, IM_COL32(92, 148, 255, 140), 12.0f, 0, 1.25f);
        fg->AddRectFilled(ImVec2(p0.x + 12.0f, p0.y),
                          ImVec2(p1.x - 12.0f, p0.y + 2.5f),
                          IM_COL32(115, 175, 255, 220),
                          2.0f);

        constexpr float padX = 22.0f;
        const float topY = p0.y + 18.0f;
        fg->AddText(ImVec2(p0.x + padX, topY),
                    IM_COL32(236, 244, 255, 255),
                    "\xef\x84\x9c   Keyboard & X-Ray Shortcuts");

        const char *hint = "ESC to close";
        const ImVec2 hintSz = ImGui::CalcTextSize(hint);
        fg->AddText(ImVec2(p1.x - padX - hintSz.x, topY + 2.0f),
                    IM_COL32(145, 175, 225, 190),
                    hint);

        const float divY = topY + 34.0f;
        fg->AddLine(ImVec2(p0.x + padX, divY),
                    ImVec2(p1.x - padX, divY),
                    IM_COL32(110, 155, 240, 65),
                    1.0f);

        constexpr float colGap = 28.0f;
        const float colW = (cardW - padX * 2.0f - colGap) * 0.5f;
        constexpr float rowH = 38.0f;

        auto drawColumn = [&](const auto &rows, float colX) {
            for (size_t i = 0; i < rows.size(); ++i) {
                const float y = divY + 14.0f + static_cast<float>(i) * rowH;
                const Row &r = rows[i];

                fg->AddText(ImVec2(colX, y + 6.0f),
                            IM_COL32(215, 226, 245, 240),
                            r.action);

                const ImVec2 kSz = ImGui::CalcTextSize(r.keys);
                const float badgeW = kSz.x + 16.0f;
                constexpr float badgeH = 24.0f;
                const ImVec2 b0(colX + colW - badgeW, y + 2.0f);
                const ImVec2 b1(colX + colW, y + 2.0f + badgeH);

                fg->AddRectFilled(b0, b1, IM_COL32(28, 42, 74, 220), 6.0f);
                fg->AddRect(b0, b1, IM_COL32(105, 155, 245, 120), 6.0f, 0, 1.0f);
                fg->AddText(ImVec2(b0.x + 8.0f, b0.y + (badgeH - kSz.y) * 0.5f),
                            IM_COL32(165, 208, 255, 255),
                            r.keys);
            }
        };

        drawColumn(kLeft, p0.x + padX);
        drawColumn(kRight, p0.x + padX + colW + colGap);
    }
};
