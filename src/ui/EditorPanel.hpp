#pragma once

#include "AppState.hpp"
#include "EditorFx.hpp"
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
#include <unordered_map>
#include <vector>

#if defined(__has_include)
#if __has_include("stb_image.h")
#define KIESEL_HAS_STB_IMAGE 1
#include "stb_image.h"
#elif __has_include("ui/stb_image.h")
#define KIESEL_HAS_STB_IMAGE 1
#include "ui/stb_image.h"
#else
#define KIESEL_HAS_STB_IMAGE 0
#endif
#else
#define KIESEL_HAS_STB_IMAGE 0
#endif

#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#else
#include <GL/gl.h>
#endif

class EditorPanel {
public:
    // In EditorPanel.hpp (include "ui/ToolbarPanel.hpp" if not already included)

    static void pasteEditor(TextEditor &editor, GLFWwindow *window) {
        if (const char *clip = ImGui::GetClipboardText(); clip && *clip) {
            editor.InsertText(clip);
            return;
        }
        if (window) {
            if (const char *glfwClip = glfwGetClipboardString(window); glfwClip && *glfwClip) {
                editor.InsertText(glfwClip);
            }
        }
    }

    static bool saveEditorFile(const AppState &state, TextEditor &editor) {
        if (state.currentFile.empty()) {
            return false;
        }

        std::filesystem::path target = state.currentFile;
        if (target.is_relative() && !state.workDir.empty()) {
            target = state.workDir / target;
        }

        const std::string text = editor.GetText();
        std::ofstream out(target, std::ios::binary);
        if (!out.is_open()) {
            return false;
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        return out.good();
    }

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
        static double savedFlashUntil = 0.0;
        static std::filesystem::path trackedFile;
        static EditorFx fx;

        if (state.currentFile != trackedFile) {
            trackedFile = state.currentFile;
            dirty = false;
        }

        const bool hasFile = !state.currentFile.empty();

        std::filesystem::path resolvedFile = state.currentFile;

        if (resolvedFile.is_relative() && !state.workDir.empty()) {
            resolvedFile = state.workDir / resolvedFile;
        }

        std::error_code pathError;
        resolvedFile = std::filesystem::absolute(resolvedFile, pathError);

        const bool isPng = hasFile && isPngFile(state.currentFile);

        constexpr float statusBarHeight = 32.0f;
        constexpr float headerBarHeight = 30.0f;
        height = std::max(height, statusBarHeight + headerBarHeight + 48.0f);

        constexpr ImGuiWindowFlags kStickyFlags = ImGuiWindowFlags_NoScrollbar
                                                  | ImGuiWindowFlags_NoScrollWithMouse;

        pushTheme();

        ImGui::BeginChild("EditorPane", ImVec2(0, height), false, kStickyFlags);

        const auto now = static_cast<float>(ImGui::GetTime());
        const bool savedFlash = ImGui::GetTime() < savedFlashUntil;

        ShortcutsModal::handleShortcuts(shortcutsState);

        // =================================================
        // BREADCRUMB + DIRTY-DOT HEADER
        // =================================================

        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(23, 25, 28, 248));
        ImGui::BeginChild("EditorBreadcrumbBar", ImVec2(0, headerBarHeight), false, kStickyFlags);
        ImGui::PopStyleColor();

        ImDrawList *hdrDl = ImGui::GetWindowDrawList();
        const ImVec2 hMin = ImGui::GetWindowPos();
        const ImVec2 hMax = ImVec2(hMin.x + ImGui::GetWindowWidth(), hMin.y + headerBarHeight);

        if (savedFlash) {
            hdrDl->AddRectFilled(ImVec2(hMin.x, hMin.y), ImVec2(hMax.x, hMin.y + 2.0f),
                                 IM_COL32(66, 214, 152, 220));
        } else if (dirty && !isPng) {
            hdrDl->AddRectFilledMultiColor(ImVec2(hMin.x, hMin.y), ImVec2(hMax.x, hMin.y + 2.0f),
                                           IM_COL32(66, 150, 250, 190),
                                           IM_COL32(148, 92, 250, 190),
                                           IM_COL32(148, 92, 250, 190),
                                           IM_COL32(66, 150, 250, 190));
        }

        hdrDl->AddLine(ImVec2(hMin.x, hMax.y - 1.0f),
                       ImVec2(hMax.x, hMax.y - 1.0f),
                       IM_COL32(255, 255, 255, 20),
                       1.0f);

        const float hdrTextY = (headerBarHeight - ImGui::GetTextLineHeight()) * 0.5f;
        ImGui::SetCursorPos(ImVec2(12.0f, hdrTextY));

        if (hasFile) {
            const auto ext = state.currentFile.extension().string();
            const ImU32 extCol = extColor(ext);
            const ImVec2 dotP = ImGui::GetCursorScreenPos();
            hdrDl->AddCircleFilled(ImVec2(dotP.x + 4.0f, dotP.y + ImGui::GetTextLineHeight() * 0.5f),
                                   3.5f, extCol);
            ImGui::Dummy(ImVec2(12.0f, ImGui::GetTextLineHeight()));
            ImGui::SameLine(0.0f, 4.0f);

            const auto parent = state.currentFile.parent_path();
            if (!parent.empty()) {
                ImGui::TextDisabled("%s", parent.filename().string().c_str());
                ImGui::SameLine(0.0f, 4.0f);
                ImGui::TextDisabled("/");
                ImGui::SameLine(0.0f, 4.0f);
            }

            const std::string fname = state.currentFile.filename().string();
            if (ImGui::SmallButton(fname.c_str())) {
                findReplaceState.open = false;
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", state.currentFile.string().c_str());

            if (savedFlash) {
                ImGui::SameLine(0.0f, 8.0f);
                ImGui::TextColored(ImVec4(0.26f, 0.84f, 0.60f, 1.0f), "SAVED");
            } else if (dirty && !isPng) {
                ImGui::SameLine(0.0f, 8.0f);
                const float b = 0.55f + 0.45f * std::sin(now * 5.0f);
                const ImVec2 dp = ImGui::GetCursorScreenPos();
                hdrDl->AddCircleFilled(ImVec2(dp.x + 4.0f, dp.y + ImGui::GetTextLineHeight() * 0.5f),
                                       3.6f,
                                       IM_COL32(82, 152, 255, static_cast<int>(255.0f * b)));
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
        // PNG IMAGE VIEWER VS CODE EDITOR
        // =================================================

        if (isPng) {
            ImGui::BeginChild("ImageSurface", ImVec2(0, -statusBarHeight), false);
            ImageTexture &tex = getOrLoadTexture(resolvedFile);
            renderImageViewer(resolvedFile, tex);
            ImGui::EndChild();
        } else {
            const bool hasTrace = xrayState.enabled && xrayState.hasResult && !xrayState.result.trace.empty();
            const float waveformHeight = (hasTrace && showWaveformStrip) ? 62.0f : 0.0f;

            ImGui::BeginChild("EditorSurface",
                              ImVec2(0, -(statusBarHeight + waveformHeight)),
                              false,
                              kStickyFlags);

            if (editorFont)
                ImGui::PushFont(editorFont);

            struct Candidate {
                std::string word;
                bool isKeyword = false;
            };

            static bool completionOpen = false;
            static bool suppressCompletion = false;
            static int completionSelection = 0;
            static std::string completionPrefix;
            static std::string completionLanguage;
            static std::vector<Candidate> completionMatches;
            static std::vector<Candidate> completionWords;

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
                        completionWords.push_back({keyword, true});
                    for (const auto &identifier: language.mIdentifiers)
                        completionWords.push_back({identifier.first, false});

                    std::sort(completionWords.begin(), completionWords.end(),
                              [](const Candidate &a, const Candidate &b) {
                                  if (a.word != b.word) return a.word < b.word;
                                  return a.isKeyword > b.isKeyword;
                              });
                    completionWords.erase(
                        std::unique(completionWords.begin(), completionWords.end(),
                                    [](const Candidate &a, const Candidate &b) { return a.word == b.word; }),
                        completionWords.end());
                    closeCompletion();
                }
            }

            const bool completionUp = completionOpen && ImGui::IsKeyPressed(ImGuiKey_UpArrow, false);
            const bool completionDown = completionOpen && ImGui::IsKeyPressed(ImGuiKey_DownArrow, false);
            const bool completionEnter = completionOpen && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
            const bool completionEscape = completionOpen && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
            const bool interceptCompletionKey = completionUp || completionDown || completionEnter || completionEscape;
            const bool keyboardWasEnabled = editor.IsHandleKeyboardInputsEnabled();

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

            const bool typing = ImGui::GetIO().InputQueueCharacters.Size > 0
                                || ImGui::IsKeyPressed(ImGuiKey_Backspace)
                                || ImGui::IsKeyPressed(ImGuiKey_Enter);
            const ImVec2 fxMin = ImGui::GetWindowPos();
            const ImVec2 fxSize = ImGui::GetWindowSize();

            editor.Render("KieselEditor");

            if (interceptCompletionKey)
                editor.SetHandleKeyboardInputs(keyboardWasEnabled);

            const bool textChanged = editor.IsTextChanged();
            if (textChanged) {
                dirty = true;
                suppressCompletion = false;
            }

            if (textChanged && typing) fx.typed(editor.GetCursorScreenPosition());
            fx.draw(fxMin, ImVec2(fxMin.x + fxSize.x, fxMin.y + fxSize.y));

            if (xrayState.enabled) {
                const std::string currentSource = editor.GetText();
                XRayProbe::update(xrayState, currentSource, textChanged, state.currentFile);
                XRayProbe::renderInlineAnnotations(xrayState, editor, editorFont);
            }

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
                applyCompletion(completionMatches[completionSelection].word);
                completionAccepted = true;
            }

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
                    for (const auto &entry: completionWords) {
                        if (entry.word.size() > prefix.size()
                            && entry.word.compare(0, prefix.size(), prefix) == 0) {
                            completionMatches.push_back(entry);
                        }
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
                    width = std::max(width, ImGui::CalcTextSize(m.word.c_str()).x);
                width += 64.0f;

                const ImVec2 end(pos.x + width, pos.y + shown * rowH + 10.0f);
                for (int k = 5; k > 0; --k)
                    dl->AddRectFilled(ImVec2(pos.x - k, pos.y - k + 4.0f),
                                      ImVec2(end.x + k, end.y + k + 4.0f),
                                      IM_COL32(0, 0, 0, 22),
                                      9.0f + k);

                dl->AddRectFilled(pos, end, IM_COL32(23, 25, 28, 252), 9.0f);
                dl->AddRect(pos, end, IM_COL32(105, 160, 255, 70), 9.0f);

                const ImVec2 mouse = ImGui::GetMousePos();
                for (int i = 0; i < shown; ++i) {
                    const int index = first + i;
                    const auto &cand = completionMatches[index];
                    const ImVec2 r0(pos.x + 3.0f, pos.y + 5.0f + rowH * i);
                    const ImVec2 r1(pos.x + width - 3.0f, r0.y + rowH);

                    const bool rowHovered = (mouse.x >= r0.x && mouse.x <= r1.x
                                             && mouse.y >= r0.y && mouse.y <= r1.y);
                    if (rowHovered) completionSelection = index;

                    if (index == completionSelection) {
                        dl->AddRectFilled(r0, r1, IM_COL32(66, 150, 250, 68), 5.0f);
                        dl->AddRectFilled(ImVec2(r0.x, r0.y + 4.0f), ImVec2(r0.x + 2.5f, r1.y - 4.0f),
                                          IM_COL32(110, 185, 255, 240), 2.0f);
                    }

                    const char *badge = cand.isKeyword ? "KW" : "SYM";
                    const ImU32 badgeCol = cand.isKeyword
                                               ? IM_COL32(168, 128, 255, 220)
                                               : IM_COL32(82, 206, 245, 220);

                    dl->AddText(font, fontSize, ImVec2(r0.x + 9.0f, r0.y + 1.0f),
                                IM_COL32(232, 238, 248, 255), cand.word.c_str());

                    const float bw = ImGui::CalcTextSize(badge).x;
                    dl->AddText(font, fontSize * 0.85f,
                                ImVec2(r1.x - bw - 8.0f, r0.y + 2.5f),
                                badgeCol, badge);

                    if (rowHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                        applyCompletion(cand.word);
                    }
                }
            }

            if (editorFont)
                ImGui::PopFont();

            if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                ImGui::OpenPopup("EditorContextMenu");
            }

            if (ImGui::BeginPopup("EditorContextMenu")) {
                if (ImGui::MenuItem("Cut")) editor.Cut();
                if (ImGui::MenuItem("Copy")) editor.Copy();
                if (ImGui::MenuItem("Paste")) pasteEditor(editor, window);
                ImGui::Separator();
                if (ImGui::MenuItem("Select All")) editor.SelectAll();
                ImGui::Separator();
                ImGui::MenuItem("Flow effects", nullptr, &fx.enabled);
                ImGui::EndPopup();
            }

            const bool editorFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
            if (editorFocused && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
                ImGuiIO &io = ImGui::GetIO();
                const bool command = io.KeyCtrl || io.KeySuper;
                if (command) {
                    if (ImGui::IsKeyPressed(ImGuiKey_C, false)) editor.Copy();
                    if (ImGui::IsKeyPressed(ImGuiKey_X, false)) editor.Cut();
                    if (ImGui::IsKeyPressed(ImGuiKey_V, false)) pasteEditor(editor, window);
                    if (ImGui::IsKeyPressed(ImGuiKey_A, false)) editor.SelectAll();
                    if (ImGui::IsKeyPressed(ImGuiKey_S, false)) {
                        if (saveEditorFile(state, editor)) {
                            dirty = false;
                            savedFlashUntil = ImGui::GetTime() + 0.9;
                            fx.saved();
                        }
                        ToolbarPanel::requestSave();
                    }
                }
            }

            ImGui::EndChild(); // EditorSurface

            if (waveformHeight > 0.0f) {
                XRayProbe::renderWaveformStrip(xrayState, waveformHeight);
            }
        }

        // =================================================
        // EDITOR STATUS BAR
        // =================================================

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(18, 20, 26, 254));
        ImGui::BeginChild("EditorStatusBar", ImVec2(0, statusBarHeight), false, kStickyFlags);
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);

        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 barMin = ImGui::GetWindowPos();
        const float barW = ImGui::GetWindowWidth();
        const ImVec2 barMax = ImVec2(barMin.x + barW, barMin.y + statusBarHeight);

        if (!isPng && xrayState.enabled) {
            const float shift = std::fmod(now * 90.0f, std::max(1.0f, barW));
            const ImU32 cA = xrayState.stale ? IM_COL32(255, 162, 54, 230) : IM_COL32(72, 214, 255, 235);
            const ImU32 cB = xrayState.stale ? IM_COL32(255, 86, 122, 210) : IM_COL32(168, 92, 255, 235);
            dl->AddRectFilledMultiColor(barMin, ImVec2(barMax.x, barMin.y + 2.0f), cA, cB, cB, cA);
            const float scanX = barMin.x + shift;
            dl->AddRectFilled(ImVec2(scanX - 24.0f, barMin.y), ImVec2(scanX + 24.0f, barMin.y + 2.0f),
                              IM_COL32(255, 255, 255, 95), 1.0f);
        } else {
            dl->AddLine(barMin, ImVec2(barMax.x, barMin.y), IM_COL32(255, 255, 255, 24), 1.0f);
        }

        const float textY = (statusBarHeight - ImGui::GetTextLineHeight()) * 0.5f;
        ImGui::SetCursorPos(ImVec2(12.0f, textY));

        if (isPng) {
            const ImageTexture &tex = getOrLoadTexture(resolvedFile);
            ImGui::TextDisabled("PNG Image");
            if (tex.valid) {
                ImGui::SameLine();
                ImGui::TextDisabled("|  %dx%d px", tex.width, tex.height);
            }
        } else {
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
            EditorFx::position(dl, barMin, barW, cursor.mLine, editor.GetTotalLines());
            ImGui::TextDisabled("Ln %d, Col %d", cursor.mLine + 1, cursor.mColumn + 1);

            if (editor.HasSelection()) {
                const int selChars = static_cast<int>(editor.GetSelectedText().size());
                ImGui::SameLine();
                ImGui::SetCursorPosY(textY);
                ImGui::TextColored(ImVec4(0.45f, 0.72f, 1.0f, 0.95f), "(%d sel)", selChars);
            }

            ImGui::SameLine();
            ImGui::SetCursorPosY(textY);
            ImGui::TextDisabled("|");

            ImGui::SameLine();
            ImGui::SetCursorPosY(textY);
            ImGui::TextDisabled("%d lines", editor.GetTotalLines());

            ImGui::SameLine(0.0f, 14.0f);
            ImGui::SetCursorPosY(textY - 5.0f);

            const bool on = xrayState.enabled;
            const char *icon = on ? "\xef\x81\xae" : "\xef\x81\xb0";
            const char *label = on ? "X-RAY LIVE" : "X-Ray";
            const std::string pillText = std::string(icon) + "  " + label;

            const ImVec2 pillPad(11.0f, 3.0f);
            const ImVec2 textSz = ImGui::CalcTextSize(pillText.c_str());
            const ImVec2 pillSize(textSz.x + pillPad.x * 2.0f + (on ? 14.0f : 0.0f),
                                  std::max(22.0f, textSz.y + pillPad.y * 2.0f));

            const ImVec2 p0 = ImGui::GetCursorScreenPos();
            const ImVec2 p1(p0.x + pillSize.x, p0.y + pillSize.y);
            const float radius = pillSize.y * 0.5f;

            if (ImGui::InvisibleButton("##XRayPill", pillSize)) {
                xrayState.enabled = !on;
                if (xrayState.enabled)
                    XRayProbe::triggerNow(xrayState, editor.GetText(), state.currentFile);
            }

            const bool hovered = ImGui::IsItemHovered();
            const float pulse = on ? (0.5f + 0.5f * std::sin(now * 7.5f)) : 0.0f;

            ImDrawList *pillDraw = ImGui::GetWindowDrawList();
            pillDraw->PushClipRect(p0, p1, true);

            if (on) {
                if (xrayState.stale) {
                    pillDraw->AddRectFilledMultiColor(
                        p0, p1,
                        IM_COL32(196, 84, 34, 255), IM_COL32(242, 142, 42, 255),
                        IM_COL32(216, 98, 66, 255), IM_COL32(142, 56, 28, 255));
                } else {
                    pillDraw->AddRectFilledMultiColor(
                        p0, p1,
                        IM_COL32(46, 118, 255, 255), IM_COL32(154, 82, 255, 255),
                        IM_COL32(82, 214, 255, 255), IM_COL32(34, 72, 210, 255));
                }
            } else {
                pillDraw->AddRectFilled(
                    p0, p1,
                    hovered ? IM_COL32(46, 52, 74, 255) : IM_COL32(28, 31, 38, 255),
                    radius);
            }

            const ImVec2 txtPos(p0.x + pillPad.x, p0.y + (pillSize.y - textSz.y) * 0.5f);
            pillDraw->AddText(txtPos,
                              on ? IM_COL32(250, 252, 255, 255) : IM_COL32(182, 196, 224, 240),
                              pillText.c_str());

            if (on) {
                const float r = 3.4f + 1.4f * pulse;
                const ImVec2 dotCenter(p1.x - pillPad.x * 0.75f, (p0.y + p1.y) * 0.5f);
                pillDraw->AddCircleFilled(dotCenter, r + 2.0f,
                                          xrayState.stale ? IM_COL32(255, 195, 90, 85) : IM_COL32(120, 235, 255, 95));
                pillDraw->AddCircleFilled(dotCenter, r,
                                          xrayState.stale
                                              ? IM_COL32(255, 224, 140, 255)
                                              : IM_COL32(195, 248, 255, 255));
            }
            pillDraw->PopClipRect();

            if (on) {
                const ImU32 glowCol = xrayState.stale
                                          ? IM_COL32(255, 155, 65, static_cast<int>(110 + 115 * pulse))
                                          : IM_COL32(138, 128, 255, static_cast<int>(110 + 115 * pulse));
                pillDraw->AddRect(ImVec2(p0.x - 2.0f, p0.y - 2.0f),
                                  ImVec2(p1.x + 2.0f, p1.y + 2.0f),
                                  glowCol, radius + 2.0f, 0, 1.8f);
                pillDraw->AddRect(p0, p1, IM_COL32(220, 238, 255, 230), radius, 0, 1.2f);
            } else {
                pillDraw->AddRect(
                    p0, p1,
                    hovered ? IM_COL32(138, 128, 255, 210) : IM_COL32(72, 86, 118, 140),
                    radius);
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
                    int frame = xrayState.scrubFrame < 0 ? last : std::clamp(xrayState.scrubFrame, 0, last);
                    int step1 = frame + 1;

                    ImGui::SameLine(0.0f, 8.0f);
                    ImGui::SetCursorPosY(textY - 4.0f);
                    if (ImGui::SmallButton(xrayState.playing ? "||" : ">")) {
                        xrayState.playing = !xrayState.playing;
                        if (xrayState.playing && frame >= last)
                            xrayState.scrubFrame = 0;
                    }
                    if (xrayState.playing && ImGui::GetTime() >= xrayState.nextStep) {
                        xrayState.scrubFrame = (frame + 1 > last) ? 0 : frame + 1;
                        xrayState.nextStep = ImGui::GetTime() + 0.25;
                    }

                    ImGui::SameLine(0.0f, 4.0f);
                    ImGui::SetCursorPosY(textY - 4.0f);
                    if (ImGui::SmallButton("<") && frame > 0) {
                        xrayState.playing = false;
                        xrayState.scrubFrame = frame - 1;
                    }

                    ImGui::SameLine(0.0f, 3.0f);
                    ImGui::SetCursorPosY(textY - 4.0f);
                    if (ImGui::SmallButton(">|") && frame < last) {
                        xrayState.playing = false;
                        xrayState.scrubFrame = frame + 1;
                    }

                    char fmt[32];
                    std::snprintf(fmt, sizeof(fmt), "t=%%d/%d", stepCount);

                    ImGui::SameLine(0.0f, 6.0f);
                    ImGui::SetCursorPosY(textY - 3.0f);
                    ImGui::SetNextItemWidth(148.0f);
                    ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(126, 214, 255, 255));
                    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(210, 140, 255, 255));
                    if (ImGui::SliderInt("##XRayScrub", &step1, 1, stepCount, fmt)) {
                        xrayState.playing = false;
                        xrayState.scrubFrame = step1 - 1;
                    }
                    ImGui::PopStyleColor(2);

                    ImGui::SameLine(0.0f, 6.0f);
                    ImGui::SetCursorPosY(textY - 4.0f);
                    if (ImGui::SmallButton(showWaveformStrip ? "Scope: ON" : "Scope: OFF")) {
                        showWaveformStrip = !showWaveformStrip;
                    }

                    const size_t changedCount = xrayState.result.trace[static_cast<size_t>(frame)].changedVariables.
                            size();
                    if (changedCount > 0) {
                        ImGui::SameLine(0.0f, 8.0f);
                        ImGui::SetCursorPosY(textY - 2.0f);
                        const ImVec2 b0 = ImGui::GetCursorScreenPos();
                        char badge[32];
                        std::snprintf(badge, sizeof(badge), "%zu Δ", changedCount);
                        const ImVec2 bSz = ImGui::CalcTextSize(badge);
                        const ImVec2 b1(b0.x + bSz.x + 12.0f, b0.y + bSz.y + 4.0f);
                        dl->AddRectFilled(b0, b1, IM_COL32(72, 214, 255, 36), 9.0f);
                        dl->AddRect(b0, b1, IM_COL32(126, 214, 255, 130), 9.0f);
                        dl->AddText(ImVec2(b0.x + 6.0f, b0.y + 2.0f),
                                    IM_COL32(175, 238, 255, 255), badge);
                        ImGui::Dummy(ImVec2(b1.x - b0.x, b1.y - b0.y));
                    }
                }

                ImGui::SameLine(0.0f, 8.0f);
                ImGui::SetCursorPosY(textY);
                if (xrayState.stale) {
                    ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.30f, 0.98f),
                                       "%s · STALE", xrayState.statusText.c_str());
                } else {
                    ImGui::TextDisabled("%s", xrayState.statusText.c_str());
                }
            }
        }

        ImGui::EndChild(); // EditorStatusBar
        ImGui::EndChild(); // EditorPane

        popTheme();

        ShortcutsModal::render(shortcutsState);
    }

private:
    struct ImageTexture {
        GLuint id = 0;
        int width = 0;
        int height = 0;
        bool valid = false;
        std::filesystem::file_time_type lastWrite{};
        std::string error;
    };

    static bool isPngFile(const std::filesystem::path &p) {
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return ext == ".png";
    }

    static ImageTexture &getOrLoadTexture(const std::filesystem::path &path) {
        static std::unordered_map<std::string, ImageTexture> cache;
        const std::string key = path.string();
        ImageTexture &entry = cache[key];

        std::error_code ec;
        const auto mtime = std::filesystem::last_write_time(path, ec);
        if (entry.valid && !ec && mtime == entry.lastWrite) {
            return entry;
        }

        if (entry.id != 0) {
            glDeleteTextures(1, &entry.id);
            entry.id = 0;
        }
        entry.valid = false;
        entry.error.clear();

#if KIESEL_HAS_STB_IMAGE
        int w = 0, h = 0, channels = 0;
        stbi_uc *pixels = stbi_load(key.c_str(), &w, &h, &channels, 4);
        if (!pixels || w <= 0 || h <= 0) {
            if (pixels) stbi_image_free(pixels);
            const char *reason = stbi_failure_reason();

            entry.error = "Failed to decode PNG: ";
            entry.error += reason ? reason : "Unknown decoding error";
            entry.error += "\nFile: " + key;
            return entry;
        }

        GLuint texId = 0;
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_2D, texId);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        stbi_image_free(pixels);

        entry.id = texId;
        entry.width = w;
        entry.height = h;
        entry.valid = true;
        entry.lastWrite = mtime;
#else
        entry.error = "stb_image.h not found — add stb_image.h to enable PNG decoding.";
#endif
        return entry;
    }

    static void renderImageViewer(const std::filesystem::path &path, const ImageTexture &tex) {
        static float zoom = 1.0f;
        static bool fitToView = true;

        ImGui::SetCursorPos(ImVec2(12.0f, 10.0f));
        if (ImGui::SmallButton(fitToView ? "Mode: Fit" : "Mode: Zoom")) {
            fitToView = !fitToView;
        }
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::BeginDisabled(fitToView);
        if (ImGui::SmallButton("-")) zoom = std::max(0.1f, zoom * 0.8f);
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::SetNextItemWidth(120.0f);
        ImGui::SliderFloat("##ImgZoom", &zoom, 0.1f, 6.0f, "%.2fx");
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::SmallButton("+")) zoom = std::min(6.0f, zoom * 1.25f);
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::SmallButton("100%")) zoom = 1.0f;
        ImGui::EndDisabled();

        ImGui::SameLine(0.0f, 12.0f);
        ImGui::TextDisabled("%s", path.filename().string().c_str());

        ImGui::Separator();

        if (!tex.valid) {
            ImGui::SetCursorPos(ImVec2(18.0f, 24.0f));
            ImGui::TextColored(ImVec4(1.0f, 0.52f, 0.48f, 1.0f), "%s",
                               tex.error.empty() ? "Unable to display PNG." : tex.error.c_str());
            return;
        }

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        float drawW = static_cast<float>(tex.width);
        float drawH = static_cast<float>(tex.height);

        if (fitToView && tex.width > 0 && tex.height > 0) {
            const float pad = 24.0f;
            const float sx = std::max(0.05f, (avail.x - pad) / drawW);
            const float sy = std::max(0.05f, (avail.y - pad) / drawH);
            const float scale = std::min({1.0f, sx, sy});
            drawW *= scale;
            drawH *= scale;
        } else {
            drawW *= zoom;
            drawH *= zoom;
        }

        ImGui::BeginChild("ImageCanvas", ImVec2(0.0f, 0.0f), false,
                          ImGuiWindowFlags_HorizontalScrollbar);

        const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
        const ImVec2 canvasSize = ImGui::GetContentRegionAvail();
        const float x = canvasPos.x + std::max(12.0f, (canvasSize.x - drawW) * 0.5f);
        const float y = canvasPos.y + std::max(12.0f, (canvasSize.y - drawH) * 0.5f);

        // Checkerboard backdrop for transparent PNGs
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const float cell = 10.0f;
        const ImU32 c1 = IM_COL32(34, 38, 46, 255);
        const ImU32 c2 = IM_COL32(48, 53, 64, 255);
        for (float py = y; py < y + drawH; py += cell) {
            const int row = static_cast<int>((py - y) / cell);
            for (float px = x; px < x + drawW; px += cell) {
                const int col = static_cast<int>((px - x) / cell);
                dl->AddRectFilled(
                    ImVec2(px, py),
                    ImVec2(std::min(px + cell, x + drawW), std::min(py + cell, y + drawH)),
                    ((row + col) & 1) ? c2 : c1);
            }
        }

        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(tex.id)), ImVec2(drawW, drawH));

        ImGui::EndChild();
    }

    static ImU32 extColor(const std::string &ext) {
        if (ext == ".qrz") return IM_COL32(72, 208, 250, 255);
        if (ext == ".aifs") return IM_COL32(188, 142, 255, 255);
        if (ext == ".dot" || ext == ".dpn") return IM_COL32(92, 158, 255, 255);
        if (ext == ".png") return IM_COL32(250, 184, 88, 255);
        return IM_COL32(150, 165, 190, 255);
    }

    static void pushTheme() {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 6.0f);
    }

    static void popTheme() {
        ImGui::PopStyleVar(3);
    }
};
