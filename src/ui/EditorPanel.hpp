#pragma once

#include "AppState.hpp"
#include "FileManager.hpp"
#include "FindReplaceOverlay.hpp"
#include "ShortcutsModal.hpp"
#include "TextEditor.h"
#include "XRayProbe.hpp"
#include "imgui.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

class EditorPanel {
public:
    static void render(const AppState &state,
                       TextEditor &editor,
                       GLFWwindow *window,
                       float height,
                       ImFont *editorFont) {
        static FindReplaceOverlay::State findReplaceState;
        static XRayProbe::State xrayState;
        static ShortcutsModal::State shortcutsState;
        static bool showWaveformStrip = true;
        static bool dirty = false;
        static std::filesystem::path trackedFile;

        if (state.currentFile != trackedFile) {
            trackedFile = state.currentFile;
            dirty = false;
        }

        constexpr float statusBarHeight = 27.0f;
        constexpr float headerBarHeight = 28.0f;
        height = std::max(height, statusBarHeight + headerBarHeight + 48.0f);

        constexpr ImGuiWindowFlags kStickyFlags = ImGuiWindowFlags_NoScrollbar
                                                  | ImGuiWindowFlags_NoScrollWithMouse;

        pushTheme();

        ImGui::BeginChild("EditorPane", ImVec2(0, height), false, kStickyFlags);

        const bool hasFile = !state.currentFile.empty();

        ShortcutsModal::handleShortcuts(shortcutsState);

        // =================================================
        // BREADCRUMB + DIRTY-DOT HEADER
        // =================================================

        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(14, 19, 34, 240));
        ImGui::BeginChild("EditorBreadcrumbBar", ImVec2(0, headerBarHeight), false, kStickyFlags);
        ImGui::PopStyleColor();

        ImDrawList *hdrDl = ImGui::GetWindowDrawList();
        const ImVec2 hMin = ImGui::GetWindowPos();
        const ImVec2 hMax = ImVec2(hMin.x + ImGui::GetWindowWidth(), hMin.y + headerBarHeight);
        hdrDl->AddLine(ImVec2(hMin.x, hMax.y - 1.0f),
                       ImVec2(hMax.x, hMax.y - 1.0f),
                       ImGui::GetColorU32(ImGuiCol_Border),
                       1.0f);

        const float hdrTextY = (headerBarHeight - ImGui::GetTextLineHeight()) * 0.5f;
        ImGui::SetCursorPos(ImVec2(12.0f, hdrTextY));

        if (hasFile) {
            const auto parent = state.currentFile.parent_path();
            const std::string label = parent.empty()
                                          ? state.currentFile.filename().string()
                                          : (parent.filename().string() + "/" + state.currentFile.filename().string());
            ImGui::TextDisabled("%s", label.c_str());

            if (dirty) {
                ImGui::SameLine(0.0f, 8.0f);
                const ImVec2 dp = ImGui::GetCursorScreenPos();
                hdrDl->AddCircleFilled(ImVec2(dp.x + 4.0f, dp.y + ImGui::GetTextLineHeight() * 0.5f),
                                       3.5f,
                                       IM_COL32(82, 152, 255, 255));
                ImGui::Dummy(ImVec2(10.0f, ImGui::GetTextLineHeight()));
            }
        } else {
            ImGui::TextDisabled("Kiesel Workspace");
        }

        const char *kHint = "Cmd+K";
        const float pillW = ImGui::CalcTextSize(kHint).x + 14.0f;
        const float rightX = ImGui::GetWindowWidth() - pillW - 44.0f;
        ImGui::SameLine();
        ImGui::SetCursorPos(ImVec2(std::max(ImGui::GetCursorPosX() + 8.0f, rightX), hdrTextY - 3.0f));
        if (ImGui::SmallButton(kHint)) {
            ImGuiIO &io = ImGui::GetIO();
            io.AddKeyEvent(ImGuiMod_Ctrl, true);
            io.AddKeyEvent(ImGuiKey_K, true);
            io.AddKeyEvent(ImGuiKey_K, false);
            io.AddKeyEvent(ImGuiMod_Ctrl, false);
        }

        ImGui::SameLine(0.0f, 6.0f);
        ImGui::SetCursorPosY(hdrTextY - 3.0f);
        if (ImGui::SmallButton("?")) {
            shortcutsState.open = !shortcutsState.open;
        }

        ImGui::EndChild(); // EditorBreadcrumbBar

        // =================================================
        // EDITOR
        // =================================================

        const bool hasTrace = xrayState.enabled && xrayState.hasResult && !xrayState.result.trace.empty();
        const float waveformHeight = (hasTrace && showWaveformStrip) ? 58.0f : 0.0f;

        ImGui::BeginChild("EditorSurface",
                          ImVec2(0, -(statusBarHeight + waveformHeight)),
                          false,
                          kStickyFlags);

        if (editorFont)
            ImGui::PushFont(editorFont);

        // =========================================================
        // AUTOCOMPLETE STATE
        // =========================================================

        static bool completionOpen = false;
        static bool suppressCompletion = false;
        static int completionSelection = 0;
        static std::string completionPrefix;
        static std::string completionLanguage;
        static std::vector<std::string> completionMatches;
        static std::vector<std::string> completionWords;

        auto closeCompletion = [&]() {
            completionOpen = false;
            completionPrefix.clear();
            completionMatches.clear();
            completionSelection = 0;
        };

        {
            const auto &language = editor.GetLanguageDefinition();

            if (completionWords.empty() || completionLanguage != language.mName) {
                completionLanguage = language.mName;
                completionWords.clear();

                for (const auto &keyword: language.mKeywords)
                    completionWords.push_back(keyword);

                for (const auto &identifier: language.mIdentifiers)
                    completionWords.push_back(identifier.first);

                std::sort(completionWords.begin(), completionWords.end());

                completionWords.erase(std::unique(completionWords.begin(), completionWords.end()),
                                      completionWords.end());

                closeCompletion();
            }
        }

        // =========================================================
        // KEYBOARD INPUT
        // =========================================================

        const bool completionUp = completionOpen && ImGui::IsKeyPressed(ImGuiKey_UpArrow, false);
        const bool completionDown = completionOpen && ImGui::IsKeyPressed(ImGuiKey_DownArrow, false);
        const bool completionEnter = completionOpen && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
        const bool completionEscape = completionOpen && ImGui::IsKeyPressed(ImGuiKey_Escape, false);

        const bool interceptCompletionKey = completionUp || completionDown || completionEnter
                                            || completionEscape;

        const bool keyboardWasEnabled = editor.IsHandleKeyboardInputsEnabled();

        // Reset X-Ray state when switching files
        static std::filesystem::path lastXRayFile;
        if (state.currentFile != lastXRayFile) {
            lastXRayFile = state.currentFile;
            const bool wasEnabled = xrayState.enabled;
            xrayState = {};
            xrayState.enabled = wasEnabled;
        }

        if (interceptCompletionKey)
            editor.SetHandleKeyboardInputs(false);

        FindReplaceOverlay::handleShortcuts(findReplaceState, editor);
        FindReplaceOverlay::render(findReplaceState, editor);

        editor.Render("KieselEditor");

        if (interceptCompletionKey)
            editor.SetHandleKeyboardInputs(keyboardWasEnabled);

        const bool textChanged = editor.IsTextChanged();
        if (textChanged) {
            dirty = true;
            suppressCompletion = false;
        }

        if (xrayState.enabled) {
            const std::string currentSource = editor.GetText();
            XRayProbe::update(xrayState, currentSource, textChanged, state.currentFile);
            XRayProbe::renderInlineAnnotations(xrayState, editor, editorFont);
        }

        // =========================================================
        // APPLY COMPLETION
        // =========================================================

        auto applyCompletion = [&](const std::string &word) {
            auto cursor = editor.GetCursorPosition();
            auto line = editor.GetCurrentLineText();

            size_t start = std::min((size_t) cursor.mColumn, line.size());

            while (start > 0
                   && (std::isalnum(static_cast<unsigned char>(line[start - 1]))
                       || line[start - 1] == '_')) {
                --start;
            }

            editor.SetSelection(TextEditor::Coordinates(cursor.mLine, (int) start), cursor);
            editor.Cut();
            editor.InsertText(word);

            suppressCompletion = true;
            closeCompletion();
        };

        // =========================================================
        // HANDLE COMPLETION NAVIGATION
        // =========================================================

        bool completionAccepted = false;

        if (completionEscape) {
            suppressCompletion = true;
            closeCompletion();
        } else if (completionUp && !completionMatches.empty()) {
            completionSelection = (completionSelection - 1 + (int) completionMatches.size())
                                  % (int) completionMatches.size();
        } else if (completionDown && !completionMatches.empty()) {
            completionSelection = (completionSelection + 1) % (int) completionMatches.size();
        } else if (completionEnter && !completionMatches.empty()) {
            applyCompletion(completionMatches[completionSelection]);
            completionAccepted = true;
        }

        // =========================================================
        // UPDATE COMPLETION MATCHES
        // =========================================================

        if (suppressCompletion) {
            closeCompletion();
        } else if (!completionEscape && !completionAccepted) {
            const auto cursor = editor.GetCursorPosition();
            const std::string line = editor.GetCurrentLineText();

            int start = std::min(cursor.mColumn, (int) line.size());

            while (start > 0) {
                const unsigned char ch = line[start - 1];

                if (!std::isalnum(ch) && ch != '_')
                    break;

                --start;
            }

            const std::string prefix = line.substr(start, cursor.mColumn - start);

            if (prefix.size() >= 2) {
                if (prefix != completionPrefix)
                    completionSelection = 0;

                completionPrefix = prefix;
                completionMatches.clear();

                for (const auto &word: completionWords) {
                    if (word.size() > prefix.size() && word.compare(0, prefix.size(), prefix) == 0)
                        completionMatches.push_back(word);
                }

                completionOpen = !completionMatches.empty();

                if (!completionMatches.empty()) {
                    completionSelection = std::min(completionSelection,
                                                   (int) completionMatches.size() - 1);
                }
            } else {
                closeCompletion();
            }
        }

        // =========================================================
        // RENDER AUTOCOMPLETE POPUP
        // =========================================================

        if (completionOpen && !completionMatches.empty()) {
            const ImVec2 cursorScreen = editor.GetCursorScreenPosition();
            const ImVec2 pos(cursorScreen.x, cursorScreen.y + ImGui::GetTextLineHeight());

            ImDrawList *dl = ImGui::GetForegroundDrawList();
            ImFont *font = ImGui::GetFont();
            const float fontSize = ImGui::GetFontSize();
            const float rowH = ImGui::GetTextLineHeightWithSpacing();

            const int total = (int) completionMatches.size();
            constexpr int maxVisible = 8;
            const int shown = std::min(total, maxVisible);
            const int first = std::max(0, completionSelection - maxVisible + 1);

            float width = 0.0f;
            for (const auto &m: completionMatches)
                width = std::max(width, ImGui::CalcTextSize(m.c_str()).x);
            width += 16.0f;

            const ImVec2 end(pos.x + width, pos.y + shown * rowH + 8.0f);
            for (int k = 4; k > 0; --k)
                dl->AddRectFilled(ImVec2(pos.x - k, pos.y - k + 3.0f),
                                  ImVec2(end.x + k, end.y + k + 3.0f),
                                  IM_COL32(0, 0, 0, 22),
                                  8.0f + k);
            dl->AddRectFilled(pos, end, IM_COL32(30, 32, 40, 250), 8.0f);
            dl->AddRect(pos, end, IM_COL32(255, 255, 255, 30), 8.0f);

            for (int i = 0; i < shown; ++i) {
                const int index = first + i;
                const ImVec2 p(pos.x + 8.0f, pos.y + 4.0f + rowH * i);

                if (index == completionSelection) {
                    dl->AddRectFilled(ImVec2(pos.x + 2.0f, p.y),
                                      ImVec2(pos.x + width - 2.0f, p.y + rowH),
                                      IM_COL32(70, 90, 140, 255),
                                      3.0f);
                }

                dl->AddText(font,
                            fontSize,
                            p,
                            IM_COL32(220, 224, 235, 255),
                            completionMatches[index].c_str());
            }
        }

        if (editorFont)
            ImGui::PopFont();

        // =================================================
        // CONTEXT MENU
        // =================================================

        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            ImGui::OpenPopup("EditorContextMenu");
        }

        if (ImGui::BeginPopup("EditorContextMenu")) {
            if (ImGui::MenuItem("Cut"))
                editor.Cut();

            if (ImGui::MenuItem("Copy"))
                editor.Copy();

            if (ImGui::MenuItem("Paste"))
                pasteFromClipboard(editor, window);

            ImGui::Separator();

            if (ImGui::MenuItem("Select All"))
                editor.SelectAll();

            ImGui::EndPopup();
        }

        // =================================================
        // KEYBOARD SHORTCUTS
        // =================================================

        const bool editorFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);

        if (editorFocused && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
            ImGuiIO &io = ImGui::GetIO();

            const bool command = io.KeyCtrl || io.KeySuper;

            if (command) {
                if (ImGui::IsKeyPressed(ImGuiKey_C, false))
                    editor.Copy();

                if (ImGui::IsKeyPressed(ImGuiKey_X, false))
                    editor.Cut();

                if (ImGui::IsKeyPressed(ImGuiKey_V, false))
                    pasteFromClipboard(editor, window);

                if (ImGui::IsKeyPressed(ImGuiKey_A, false))
                    editor.SelectAll();

                if (ImGui::IsKeyPressed(ImGuiKey_S, false)) {
                    saveFile(state, editor);
                    dirty = false;
                }
            }
        }

        ImGui::EndChild(); // EditorSurface

        // =================================================
        // COLLAPSIBLE MINI-WAVEFORM STRIP
        // =================================================

        if (waveformHeight > 0.0f) {
            XRayProbe::renderWaveformStrip(xrayState, waveformHeight);
        }

        // =================================================
        // EDITOR STATUS BAR (STICKY FOOTER)
        // =================================================

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 0.0f));
        ImGui::BeginChild("EditorStatusBar", ImVec2(0, statusBarHeight), false, kStickyFlags);
        ImGui::PopStyleVar(2);

        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 barMin = ImGui::GetWindowPos();
        const ImVec2 barMax = ImVec2(barMin.x + ImGui::GetWindowWidth(), barMin.y + statusBarHeight);
        dl->AddLine(ImVec2(barMin.x, barMin.y),
                    ImVec2(barMax.x, barMin.y),
                    ImGui::GetColorU32(ImGuiCol_Border),
                    1.0f);

        const float textY = (statusBarHeight - ImGui::GetTextLineHeight()) * 0.5f;
        ImGui::SetCursorPos(ImVec2(12.0f, textY));

        if (hasFile) {
            const std::string extension = state.currentFile.extension().string();
            ImGui::TextDisabled("%s", extension.empty() ? "Quartz" : extension.c_str());
        } else {
            ImGui::TextDisabled("Quartz");
        }

        ImGui::SameLine();
        ImGui::SetCursorPosY(textY);
        ImGui::TextDisabled("|");

        ImGui::SameLine();
        ImGui::SetCursorPosY(textY);
        const auto cursor = editor.GetCursorPosition();
        ImGui::TextDisabled("Ln %d, Col %d", cursor.mLine + 1, cursor.mColumn + 1);

        ImGui::SameLine();
        ImGui::SetCursorPosY(textY);
        ImGui::TextDisabled("|");

        ImGui::SameLine();
        ImGui::SetCursorPosY(textY);
        ImGui::TextDisabled("%d lines", editor.GetTotalLines());

        ImGui::SameLine(0.0f, 16.0f);
        ImGui::SetCursorPosY(textY - 4.0f);

        const bool on = xrayState.enabled;
        const char *icon = on ? "\xef\x81\xae" : "\xef\x81\xb0";
        const char *label = on ? "X-RAY LIVE" : "X-Ray";
        const std::string pillText = std::string(icon) + "  " + label;

        const ImVec2 pillPad(10.0f, 3.0f);
        const ImVec2 textSz = ImGui::CalcTextSize(pillText.c_str());
        const ImVec2 pillSize(textSz.x + pillPad.x * 2.0f + (on ? 12.0f : 0.0f),
                              std::max(19.0f, textSz.y + pillPad.y * 2.0f));

        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        const ImVec2 p1(p0.x + pillSize.x, p0.y + pillSize.y);
        const float radius = pillSize.y * 0.5f;

        if (ImGui::InvisibleButton("##XRayPill", pillSize)) {
            xrayState.enabled = !on;
            if (xrayState.enabled)
                XRayProbe::triggerNow(xrayState, editor.GetText(), state.currentFile);
        }

        const bool hovered = ImGui::IsItemHovered();
        const float pulse = on
                                ? (0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 6.0f))
                                : 0.0f;

        ImDrawList *pillDraw = ImGui::GetWindowDrawList();
        pillDraw->PushClipRect(p0, p1, true);

        if (on) {
            pillDraw->AddRectFilledMultiColor(
                p0, p1,
                IM_COL32(42, 92, 225, 255),
                IM_COL32(78, 138, 255, 255),
                IM_COL32(56, 108, 240, 255),
                IM_COL32(30, 66, 185, 255)
            );
        } else {
            pillDraw->AddRectFilled(
                p0, p1,
                hovered ? IM_COL32(36, 46, 68, 255) : IM_COL32(24, 30, 44, 255),
                radius
            );
        }

        const ImVec2 txtPos(p0.x + pillPad.x, p0.y + (pillSize.y - textSz.y) * 0.5f);
        pillDraw->AddText(txtPos,
                          on ? IM_COL32(245, 250, 255, 255) : IM_COL32(175, 190, 215, 235),
                          pillText.c_str());

        if (on) {
            const float r = 3.2f + 1.1f * pulse;
            const ImVec2 dotCenter(p1.x - pillPad.x * 0.75f, (p0.y + p1.y) * 0.5f);
            pillDraw->AddCircleFilled(dotCenter, r, IM_COL32(160, 235, 255, 255));
        }
        pillDraw->PopClipRect();

        if (on) {
            pillDraw->AddRect(
                ImVec2(p0.x - 1.5f, p0.y - 1.5f),
                ImVec2(p1.x + 1.5f, p1.y + 1.5f),
                IM_COL32(115, 170, 255, static_cast<int>(90 + 95 * pulse)),
                radius + 1.5f, 0, 1.5f
            );
            pillDraw->AddRect(p0, p1, IM_COL32(165, 205, 255, 210), radius, 0, 1.2f);
        } else {
            pillDraw->AddRect(
                p0, p1,
                hovered ? IM_COL32(110, 155, 235, 180) : IM_COL32(70, 86, 118, 130),
                radius
            );
        }

        if (hovered) {
            ImGui::SetTooltip("%s", on
                                        ? "Disable live X-Ray inline trace & time-travel scrubber"
                                        : "Enable live X-Ray inline trace & time-travel scrubber");
        }

        if (xrayState.enabled) {
            if (xrayState.hasResult && !xrayState.result.trace.empty()) {
                const int stepCount = std::min(10, static_cast<int>(xrayState.result.trace.size()));
                const int last = std::max(0, stepCount - 1);
                int frame = xrayState.scrubFrame < 0
                                ? last
                                : std::clamp(xrayState.scrubFrame, 0, last);
                int step1 = frame + 1;

                char fmt[32];
                std::snprintf(fmt, sizeof(fmt), "t=%%d / %d", stepCount);

                ImGui::SameLine();
                ImGui::SetCursorPosY(textY - 2.0f);
                ImGui::SetNextItemWidth(175.0f);
                if (ImGui::SliderInt("##XRayScrub", &step1, 1, stepCount, fmt)) {
                    xrayState.scrubFrame = step1 - 1;
                }

                ImGui::SameLine(0.0f, 6.0f);
                ImGui::SetCursorPosY(textY - 2.0f);
                if (ImGui::SmallButton(showWaveformStrip ? "Wave: ON" : "Wave: OFF")) {
                    showWaveformStrip = !showWaveformStrip;
                }
            }

            ImGui::SameLine();
            ImGui::SetCursorPosY(textY);
            ImGui::TextDisabled("%s%s", xrayState.statusText.c_str(),
                                xrayState.stale ? "  (out of date: save and compile)" : "");
        }

        ImGui::EndChild(); // EditorStatusBar
        ImGui::EndChild(); // EditorPane

        popTheme();

        ShortcutsModal::render(shortcutsState);
    }

private:
    static void pushTheme() {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 6.0f);
    }

    static void popTheme() {
        ImGui::PopStyleVar(3);
    }

    static void saveFile(const AppState &state, TextEditor &editor) {
        if (state.currentFile.empty())
            return;

        FileManager::writeFile(state.currentFile, editor.GetText());
    }

    static void pasteFromClipboard(TextEditor &editor, GLFWwindow *window) {
        if (!window)
            return;

        const char *clip = glfwGetClipboardString(window);

        if (clip && *clip)
            editor.InsertText(std::string(clip));
    }
};
