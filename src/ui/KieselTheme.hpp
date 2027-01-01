#pragma once

#include "AppState.hpp"
#include "TextEditor.h"
#include "imgui.h"
#include <algorithm>
#include <array>
#include <cmath>

// Single source of truth for Kiesel's dark-glass palette, geometry, and chrome.
namespace kiesel::ui {
    inline constexpr ImVec4 kAccent{0.26f, 0.59f, 0.98f, 1.0f}; // Electric cobalt
    inline constexpr ImVec4 kAccentHot{0.44f, 0.76f, 1.0f, 1.0f}; // Crisp cyan highlight
    inline constexpr ImVec4 kPulse{0.62f, 0.42f, 1.0f, 1.0f}; // Subtle violet secondary
    inline constexpr ImVec4 kBackground{0.055f, 0.068f, 0.096f, 1.0f};
    inline constexpr ImVec4 kSurfaceBase{0.15f, 0.19f, 0.26f, 1.0f};

    inline ImVec4 accent(float a = 1.0f) { return {kAccent.x, kAccent.y, kAccent.z, a}; }
    inline ImVec4 pulse(float a = 1.0f) { return {kPulse.x, kPulse.y, kPulse.z, a}; }

    inline ImVec4 lerpVec(const ImVec4 &a, const ImVec4 &b, float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return {
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t,
            a.w + (b.w - a.w) * t,
        };
    }

    // Neutral-slate surface ramp: avoids blowing dark panels into neon blue.
    inline ImVec4 surface(float t) { return lerpVec(kBackground, kSurfaceBase, t); }

    // Controlled accent tinting for borders, hover fills, and active states.
    inline ImVec4 shade(float t) { return lerpVec(kBackground, kAccent, t * 0.65f); }

    inline ImU32 color(const ImVec4 &c) { return ImGui::GetColorU32(c); }

    inline ImU32 rgba(int r, int g, int b, float alpha = 1.0f) {
        const int a = static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f);
        return IM_COL32(r, g, b, a);
    }

    inline float glide(float now, float to, float speed) {
        const float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
        return now + (to - now) * (1.0f - std::exp(-speed * dt));
    }

    inline void applyTheme() {
        ImGui::StyleColorsDark();
        ImGuiStyle &s = ImGui::GetStyle();
        s.WindowRounding = s.ChildRounding = s.PopupRounding = 10.0f;
        s.FrameRounding = s.GrabRounding = s.TabRounding = s.ScrollbarRounding = 8.0f;
        s.WindowPadding = ImVec2(12.0f, 10.0f);
        s.FramePadding = ImVec2(10.0f, 7.0f);
        s.ItemSpacing = ImVec2(8.0f, 7.0f);
        s.ScrollbarSize = 10.0f;
        s.WindowBorderSize = s.FrameBorderSize = 0.0f;
        s.ChildBorderSize = s.PopupBorderSize = 1.0f;

        ImVec4 *c = s.Colors;
        c[ImGuiCol_WindowBg] = kBackground;
        c[ImGuiCol_ChildBg] = surface(0.10f);
        c[ImGuiCol_PopupBg] = surface(0.24f);
        c[ImGuiCol_Border] = accent(0.18f);
        c[ImGuiCol_Separator] = accent(0.22f);
        c[ImGuiCol_FrameBg] = surface(0.32f);
        c[ImGuiCol_FrameBgHovered] = surface(0.48f);
        c[ImGuiCol_FrameBgActive] = lerpVec(surface(0.55f), kAccent, 0.28f);
        c[ImGuiCol_Button] = surface(0.36f);
        c[ImGuiCol_ButtonHovered] = lerpVec(surface(0.50f), kAccent, 0.30f);
        c[ImGuiCol_ButtonActive] = lerpVec(surface(0.45f), kAccent, 0.55f);
        c[ImGuiCol_Header] = accent(0.18f);
        c[ImGuiCol_HeaderHovered] = accent(0.30f);
        c[ImGuiCol_HeaderActive] = accent(0.44f);
        c[ImGuiCol_CheckMark] = kAccentHot;
        c[ImGuiCol_SliderGrab] = kAccent;
        c[ImGuiCol_SliderGrabActive] = kAccentHot;
        c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
        c[ImGuiCol_ScrollbarGrab] = surface(0.65f);
        c[ImGuiCol_ScrollbarGrabHovered] = accent(0.48f);
        c[ImGuiCol_ScrollbarGrabActive] = accent(0.72f);
        c[ImGuiCol_TextSelectedBg] = accent(0.34f);
    }

    inline void applyEditorPalette(TextEditor &editor) {
        using P = TextEditor::PaletteIndex;
        auto p = TextEditor::GetDarkPalette();
        const auto set = [&p](P i, ImU32 v) { p[static_cast<int>(i)] = v; };

        constexpr ImU32 text = IM_COL32(228, 236, 248, 255);
        constexpr ImU32 muted = IM_COL32(114, 130, 158, 255);

        set(P::Default, text);
        set(P::Identifier, text);
        set(P::Punctuation, IM_COL32(162, 182, 214, 255));
        set(P::Cursor, IM_COL32(112, 194, 255, 255));
        set(P::Keyword, IM_COL32(106, 174, 255, 255));
        set(P::KnownIdentifier, IM_COL32(94, 224, 236, 255));
        set(P::Number, IM_COL32(182, 150, 255, 255));
        set(P::String, IM_COL32(126, 222, 174, 255));
        set(P::CharLiteral, IM_COL32(126, 222, 174, 255));
        set(P::Preprocessor, IM_COL32(246, 184, 102, 255));
        set(P::PreprocIdentifier, IM_COL32(255, 148, 122, 255));
        set(P::Comment, muted);
        set(P::MultiLineComment, muted);
        set(P::LineNumber, IM_COL32(78, 96, 128, 255));
        set(P::Background, color(kBackground));
        set(P::Selection, rgba(66, 150, 250, 0.36f));
        set(P::CurrentLineFill, rgba(66, 150, 250, 0.09f));
        set(P::CurrentLineFillInactive, rgba(66, 150, 250, 0.05f));
        editor.SetPalette(p);
    }

    inline void activityBar(AppState &state) {
        using View = AppState::SidebarView;
        static constexpr std::array<View, 4> kViews = {
            View::Explorer, View::Search, View::SourceControl, View::Debug
        };
        static constexpr std::array<const char *, 4> kIcons = {
            "\xef\x81\xbc", "\xef\x80\x82", "\xef\x84\xa6", "\xef\x86\x88"
        };
        static constexpr std::array<const char *, 4> kTips = {
            "Explorer", "Search", "Source Control", "Run and Debug"
        };

        static std::array<float, 4> hover{};
        static float marker = -1.0f;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, rgba(14, 17, 24, 1.0f));
        ImGui::BeginChild("ActivityBar", ImVec2(48.0f, 0.0f), false);
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();

        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetWindowPos();
        const float h = ImGui::GetWindowHeight();
        const auto time = static_cast<float>(ImGui::GetTime());

        // Subtle right hairline separating rail from sidebar.
        dl->AddLine(ImVec2(origin.x + 47.0f, origin.y),
                    ImVec2(origin.x + 47.0f, origin.y + h),
                    rgba(120, 165, 235, 0.14f), 1.0f);

        for (int i = 0; i < 4; ++i) {
            const bool active = state.showSidebar && (state.activeSidebar == kViews[i]);
            const float topOffset = 8.0f + static_cast<float>(i) * 46.0f;
            const ImVec2 a(origin.x + 4.0f, origin.y + topOffset);
            const ImVec2 b(a.x + 40.0f, a.y + 40.0f);

            ImGui::SetCursorScreenPos(a);
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("view", ImVec2(40.0f, 40.0f))) {
                if (state.showSidebar && state.activeSidebar == kViews[i]) {
                    state.showSidebar = false;
                } else {
                    state.activeSidebar = kViews[i];
                    state.showSidebar = true;
                }
            }
            const bool over = ImGui::IsItemHovered();
            if (over) {
                ImGui::SetTooltip("%s", kTips[i]);
            }
            ImGui::PopID();

            hover[i] = glide(hover[i], over ? 1.0f : 0.0f, 15.0f);
            if (active) {
                marker = (marker < 0.0f) ? topOffset : glide(marker, topOffset, 17.0f);
            }

            const float pillAlpha = (active ? 0.22f : 0.0f) + 0.14f * hover[i];
            if (pillAlpha > 0.005f) {
                dl->AddRectFilled(a, b, rgba(66, 150, 250, pillAlpha), 9.0f);
                dl->AddRect(a, b, rgba(110, 185, 255, pillAlpha * 1.15f), 9.0f, 0, 1.0f);
            }

            const ImVec2 iconSize = ImGui::CalcTextSize(kIcons[i]);
            const float lift = -2.0f * hover[i];
            const float iconAlpha = active ? 1.0f : (0.56f + 0.38f * hover[i]);
            const ImU32 iconCol = active
                                      ? color(kAccentHot)
                                      : rgba(226, 236, 250, iconAlpha);
            dl->AddText(ImVec2(a.x + (40.0f - iconSize.x) * 0.5f,
                               a.y + (40.0f - iconSize.y) * 0.5f + lift),
                        iconCol, kIcons[i]);
        }

        if (state.showSidebar && marker >= 0.0f) {
            const float glow = 0.78f + 0.22f * std::sin(time * 4.2f);
            const ImVec2 barA(origin.x + 1.0f, origin.y + marker + 8.0f);
            const ImVec2 barB(origin.x + 4.0f, origin.y + marker + 32.0f);
            dl->AddRectFilled(ImVec2(barA.x - 1.0f, barA.y - 1.0f),
                              ImVec2(barB.x + 2.0f, barB.y + 1.0f),
                              rgba(66, 150, 250, 0.22f * glow), 4.0f);
            dl->AddRectFilledMultiColor(barA, barB,
                                        color(kAccentHot), color(kAccentHot),
                                        color(kPulse), color(kPulse));
        }

        ImGui::EndChild();
    }

    inline void workspaceTabs(AppState &state) {
        using View = AppState::WorkspaceView;
        static constexpr std::array<View, 3> kViews = {
            View::Editor, View::AIFSVisualizer, View::QuartzAI
        };
        static constexpr std::array<const char *, 3> kLabels = {
            "Quartz Editor", "AIFS Visualizer", "Quartz AI"
        };

        static float tabX = -1.0f;
        static float tabW = 0.0f;

        ImGui::PushStyleColor(ImGuiCol_ChildBg, rgba(16, 20, 28, 1.0f));
        ImGui::BeginChild("WorkspaceTabs", ImVec2(0.0f, 38.0f), false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleColor();

        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetWindowPos();
        const float w = ImGui::GetWindowWidth();

        dl->AddLine(ImVec2(origin.x, origin.y + 37.0f),
                    ImVec2(origin.x + w, origin.y + 37.0f),
                    rgba(120, 165, 235, 0.14f), 1.0f);

        float left = 6.0f;
        for (std::size_t i = 0; i < kViews.size(); ++i) {
            const float width = ImGui::CalcTextSize(kLabels[i]).x + 36.0f;
            const bool active = state.activeWorkspaceView == kViews[i];

            ImGui::SetCursorScreenPos(ImVec2(origin.x + left, origin.y + 4.0f));
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("tab", ImVec2(width, 30.0f))) {
                state.activeWorkspaceView = kViews[i];
            }
            const bool over = ImGui::IsItemHovered();
            ImGui::PopID();

            if (active) {
                tabX = (tabX < 0.0f) ? left : glide(tabX, left, 15.0f);
                tabW = (tabW <= 0.0f) ? width : glide(tabW, width, 13.0f);
            }

            const float textAlpha = active ? 1.0f : (over ? 0.88f : 0.56f);
            const ImVec2 textPos(origin.x + left + 18.0f,
                                 origin.y + 19.0f - ImGui::GetFontSize() * 0.5f);
            dl->AddText(textPos, rgba(232, 240, 252, textAlpha), kLabels[i]);

            left += width + 6.0f;
        }

        if (tabW > 0.0f) {
            const ImVec2 a(origin.x + tabX, origin.y + 4.0f);
            const ImVec2 b(a.x + tabW, origin.y + 34.0f);
            dl->AddRectFilled(a, b, rgba(66, 150, 250, 0.16f), 8.0f);
            dl->AddRect(a, b, rgba(110, 185, 255, 0.24f), 8.0f, 0, 1.0f);
            dl->AddRectFilledMultiColor(
                ImVec2(a.x + 12.0f, b.y - 2.5f),
                ImVec2(b.x - 12.0f, b.y),
                color(kAccentHot), color(kPulse), color(kPulse), color(kAccentHot));
        }

        ImGui::EndChild();
    }

    // Draggable divider. Returns mouse delta while actively dragged.
    inline float splitter(const char *id, ImVec2 size, bool vertical) {
        ImGui::InvisibleButton(id, size);
        const bool active = ImGui::IsItemActive();
        const bool over = ImGui::IsItemHovered();

        float *glow = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetItemID(), 0.0f);
        *glow = glide(*glow, (active || over) ? 1.0f : 0.0f, 14.0f);

        const ImVec2 mn = ImGui::GetItemRectMin();
        const ImVec2 mx = ImGui::GetItemRectMax();
        const ImVec2 mid((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
        const float half = 0.6f + 1.4f * (*glow);

        const ImVec2 a = vertical ? ImVec2(mid.x - half, mn.y) : ImVec2(mn.x, mid.y - half);
        const ImVec2 b = vertical ? ImVec2(mid.x + half, mx.y) : ImVec2(mx.x, mid.y + half);

        ImDrawList *dl = ImGui::GetWindowDrawList();
        if (*glow > 0.05f) {
            dl->AddRectFilled(
                ImVec2(a.x - 2.0f, a.y),
                ImVec2(b.x + 2.0f, b.y),
                rgba(66, 150, 250, 0.16f * (*glow)), 3.0f);
        }
        dl->AddRectFilled(a, b, rgba(110, 185, 255, 0.22f + 0.72f * (*glow)), 2.0f);

        if (active || over) {
            ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
        }
        if (!active) {
            return 0.0f;
        }
        return vertical ? ImGui::GetIO().MouseDelta.x : ImGui::GetIO().MouseDelta.y;
    }
} // namespace kiesel::ui
