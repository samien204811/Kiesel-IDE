#pragma once

#include "AppState.hpp"
#include "FileManager.hpp"
#include "TextEditor.h"
#include "imgui.h"
#include "FindReplaceOverlay.hpp"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cctype>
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

        constexpr float statusBarHeight = 27.0f;
        height = std::max(height, statusBarHeight + 48.0f);

        constexpr ImGuiWindowFlags kStickyFlags = ImGuiWindowFlags_NoScrollbar
                                                  | ImGuiWindowFlags_NoScrollWithMouse;

        ImGui::BeginChild("EditorPane", ImVec2(0, height), false, kStickyFlags);

        const bool hasFile = !state.currentFile.empty();

        const std::string filename = hasFile
                                         ? state.currentFile.filename().string()
                                         : "No file open";
        // // =================================================
        // // EDITOR HEADER
        // // =================================================

        // ImGui::BeginChild("EditorHeader", ImVec2(0, 52), false);

        // // Filename
        // ImGui::SetCursorPos(ImVec2(12, 8));

        // ImGui::AlignTextToFramePadding();

        // if (hasFile) {
        //     ImGui::TextColored(ImVec4(0.85f, 0.88f, 0.94f, 1.0f), "%s", filename.c_str());
        // } else {
        //     ImGui::TextDisabled("%s", filename.c_str());
        // }

        // // Editing actions
        // const float buttonWidth = 34.0f;
        // const float spacing = 5.0f;
        // const float totalWidth = buttonWidth * 3 + spacing * 2;

        // ImGui::SameLine(ImGui::GetWindowWidth() - totalWidth - 12.0f);

        // ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7, 5));

        // ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing, 4));

        // if (ImGui::SmallButton("Copy"))
        //     editor.Copy();

        // ImGui::SameLine();

        // if (ImGui::SmallButton("Paste"))
        //     pasteFromClipboard(editor, window);

        // ImGui::SameLine();

        // if (ImGui::SmallButton("All"))
        //     editor.SelectAll();

        // ImGui::PopStyleVar(2);

        // // File breadcrumb
        // ImGui::SetCursorPos(ImVec2(12, 32));

        // if (hasFile) {
        //     const std::string rootName = state.workDir.filename().empty()
        //                                      ? state.workDir.string()
        //                                      : state.workDir.filename().string();

        //     ImGui::TextDisabled("%s", rootName.c_str());

        //     const auto relativePath = state.currentFile.lexically_relative(state.workDir);

        //     for (const auto &part : relativePath) {
        //         ImGui::SameLine();

        //         ImGui::TextDisabled("/");

        //         ImGui::SameLine();

        //         const std::string component = part.string();

        //         if (part == relativePath.filename())
        //             ImGui::Text("%s", component.c_str());
        //         else
        //             ImGui::TextDisabled("%s", component.c_str());
        //     }
        // } else {
        //     ImGui::TextDisabled("Kiesel Workspace");
        // }

        // ImGui::EndChild();

        // =================================================
        // EDITOR
        // =================================================

        ImGui::BeginChild("EditorSurface", ImVec2(0, -statusBarHeight), false, kStickyFlags);

        if (editorFont)
            ImGui::PushFont(editorFont);

        // =========================================================
        // AUTOCOMPLETE STATE
        // =========================================================

        static bool completionOpen = false;
        static bool suppressCompletion = false; // true after accept/escape, until the user types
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

        // Build completion words from the active language definition.
        // Rebuilt if the language changes (e.g. you open a different file type).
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
        const bool completionDown = completionOpen
                                    && ImGui::IsKeyPressed(ImGuiKey_DownArrow, false);
        const bool completionEnter = completionOpen && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
        const bool completionEscape = completionOpen && ImGui::IsKeyPressed(ImGuiKey_Escape, false);

        const bool interceptCompletionKey = completionUp || completionDown || completionEnter
                                            || completionEscape;

        const bool keyboardWasEnabled = editor.IsHandleKeyboardInputsEnabled();

        if (interceptCompletionKey)
            editor.SetHandleKeyboardInputs(false);

        FindReplaceOverlay::handleShortcuts(findReplaceState, editor);
        FindReplaceOverlay::render(findReplaceState, editor);

        editor.Render("KieselEditor");

        if (interceptCompletionKey)
            editor.SetHandleKeyboardInputs(keyboardWasEnabled);

        // Real typing/deleting re-enables suggestions. Our own InsertText/Cut
        // happen after Render, so their changed flag is reset by the next Render
        // and never reaches this check.
        if (editor.IsTextChanged())
            suppressCompletion = false;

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

            editor.Cut(); // see note 3 below about the clipboard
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
                    // word.size() > prefix.size() skips the exact word already typed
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
        // RENDER AUTOCOMPLETE POPUP (foreground draw list, keyboard only)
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

            dl->AddRectFilled(pos,
                              ImVec2(pos.x + width, pos.y + shown * rowH + 8.0f),
                              IM_COL32(30, 32, 40, 250),
                              4.0f);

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

                if (ImGui::IsKeyPressed(ImGuiKey_S, false))
                    saveFile(state, editor);
            }
        }

        ImGui::EndChild();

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

        ImGui::EndChild();

        ImGui::EndChild(); // EditorPane
    }

private:
    // =====================================================
    // SAVE
    // =====================================================

    static void saveFile(const AppState &state, TextEditor &editor) {
        if (state.currentFile.empty())
            return;

        FileManager::writeFile(state.currentFile, editor.GetText());
    }

    // =====================================================
    // CLIPBOARD
    // =====================================================

    static void pasteFromClipboard(TextEditor &editor, GLFWwindow *window) {
        if (!window)
            return;

        const char *clip = glfwGetClipboardString(window);

        if (clip && *clip)
            editor.InsertText(std::string(clip));
    }
};
