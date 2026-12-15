#pragma once

#include "AppState.hpp"
#include "FileManager.hpp"
#include "TextEditor.h"
#include "imgui.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

class EditorPanel
{
public:
    static void render(const AppState &state,
                       TextEditor &editor,
                       GLFWwindow *window,
                       float height,
                       ImFont *editorFont)
    {
        ImGui::BeginChild("EditorPane", ImVec2(0, height), false);

        const bool hasFile = !state.currentFile.empty();

        const std::string filename = hasFile ? state.currentFile.filename().string()
                                             : "No file open";

        // =================================================
        // EDITOR HEADER
        // =================================================

        ImGui::BeginChild("EditorHeader", ImVec2(0, 52), false);

        // Filename
        ImGui::SetCursorPos(ImVec2(12, 8));

        ImGui::AlignTextToFramePadding();

        if (hasFile) {
            ImGui::TextColored(ImVec4(0.85f, 0.88f, 0.94f, 1.0f), "%s", filename.c_str());
        } else {
            ImGui::TextDisabled("%s", filename.c_str());
        }

        // Editing actions
        const float buttonWidth = 34.0f;
        const float spacing = 5.0f;
        const float totalWidth = buttonWidth * 3 + spacing * 2;

        ImGui::SameLine(ImGui::GetWindowWidth() - totalWidth - 12.0f);

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7, 5));

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing, 4));

        if (ImGui::SmallButton("Copy"))
            editor.Copy();

        ImGui::SameLine();

        if (ImGui::SmallButton("Paste"))
            pasteFromClipboard(editor, window);

        ImGui::SameLine();

        if (ImGui::SmallButton("All"))
            editor.SelectAll();

        ImGui::PopStyleVar(2);

        // File breadcrumb
        ImGui::SetCursorPos(ImVec2(12, 32));

        if (hasFile) {
            const std::string rootName = state.workDir.filename().empty()
                                             ? state.workDir.string()
                                             : state.workDir.filename().string();

            ImGui::TextDisabled("%s", rootName.c_str());

            const auto relativePath = state.currentFile.lexically_relative(state.workDir);

            for (const auto &part : relativePath) {
                ImGui::SameLine();

                ImGui::TextDisabled("/");

                ImGui::SameLine();

                const std::string component = part.string();

                if (part == relativePath.filename())
                    ImGui::Text("%s", component.c_str());
                else
                    ImGui::TextDisabled("%s", component.c_str());
            }
        } else {
            ImGui::TextDisabled("Kiesel Workspace");
        }

        ImGui::EndChild();

        // =================================================
        // EDITOR
        // =================================================

        ImGui::Separator();

        const float statusBarHeight = 27.0f;

        ImGui::BeginChild("EditorSurface", ImVec2(0, -statusBarHeight), false);

        if (editorFont)
            ImGui::PushFont(editorFont);

        // Persistent autocomplete state.
        static bool completionOpen = false;
        static int completionSelection = 0;
        static std::string completionPrefix;
        static std::vector<std::string> completionMatches;
        static std::vector<std::string> completionWords;

        // Build the completion list from the active language definition.
        if (completionWords.empty()) {
            const auto &language = editor.GetLanguageDefinition();

            for (const auto &keyword : language.mKeywords)
                completionWords.push_back(keyword);

            for (const auto &identifier : language.mIdentifiers)
                completionWords.push_back(identifier.first);

            std::sort(completionWords.begin(), completionWords.end());
            completionWords.erase(std::unique(completionWords.begin(), completionWords.end()),
                                  completionWords.end());
        }

        // Intercept navigation keys while the completion popup is open.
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

        editor.Render("KieselEditor");

        if (interceptCompletionKey)
            editor.SetHandleKeyboardInputs(keyboardWasEnabled);

        // Replace the partially typed identifier with the selected suggestion.
        auto applyCompletion = [&](const std::string &candidate) {
            const auto cursor = editor.GetCursorPosition();
            const std::string line = editor.GetCurrentLineText();

            int start = std::min(cursor.mColumn, (int) line.size());

            while (start > 0) {
                const unsigned char ch = line[start - 1];

                if (!std::isalnum(ch) && ch != '_')
                    break;

                --start;
            }

            editor.SetSelection(TextEditor::Coordinates(cursor.mLine, start), cursor);

            editor.InsertText(candidate);

            completionOpen = false;
            completionPrefix.clear();
        };

        // Handle popup navigation.
        if (completionEscape) {
            completionOpen = false;
            completionPrefix.clear();
        } else if (completionUp && !completionMatches.empty()) {
            completionSelection = (completionSelection - 1 + (int) completionMatches.size())
                                  % (int) completionMatches.size();
        } else if (completionDown && !completionMatches.empty()) {
            completionSelection = (completionSelection + 1) % (int) completionMatches.size();
        } else if (completionEnter && !completionMatches.empty()) {
            applyCompletion(completionMatches[completionSelection]);
        }

        // Recalculate the prefix after normal editor input.
        if (!completionEscape && !completionEnter) {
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

                for (const auto &word : completionWords) {
                    if (word.compare(0, prefix.size(), prefix) == 0)
                        completionMatches.push_back(word);
                }

                completionOpen = !completionMatches.empty();

                if (!completionMatches.empty()) {
                    completionSelection = std::min(completionSelection,
                                                   (int) completionMatches.size() - 1);
                }
            } else {
                completionOpen = false;
                completionPrefix.clear();
                completionMatches.clear();
            }
        }

        // Render the completion popup beside the editor cursor.
        if (completionOpen && !completionMatches.empty()) {
            const ImVec2 cursorScreen = editor.GetCursorScreenPosition();

            ImGui::SetNextWindowPos(
                ImVec2(cursorScreen.x, cursorScreen.y + ImGui::GetTextLineHeight()));

            ImGui::SetNextWindowBgAlpha(0.97f);

            const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
                                           | ImGuiWindowFlags_AlwaysAutoResize
                                           | ImGuiWindowFlags_NoMove
                                           | ImGuiWindowFlags_NoSavedSettings
                                           | ImGuiWindowFlags_NoFocusOnAppearing
                                           | ImGuiWindowFlags_NoNavFocus;

            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 6));

            if (ImGui::Begin("##QuartzAutocomplete", nullptr, flags)) {
                for (int i = 0; i < (int) completionMatches.size(); ++i) {
                    const bool selected = (i == completionSelection);

                    if (ImGui::Selectable(completionMatches[i].c_str(), selected)) {
                        applyCompletion(completionMatches[i]);
                        break;
                    }
                }
            }

            ImGui::End();
            ImGui::PopStyleVar();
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
        // EDITOR STATUS BAR
        // =================================================

        ImGui::BeginChild("EditorStatusBar", ImVec2(0, statusBarHeight), false);

        ImGui::SetCursorPos(ImVec2(12, 5));

        if (hasFile) {
            const std::string extension = state.currentFile.extension().string();

            ImGui::TextDisabled("%s", extension.empty() ? "Quartz" : extension.c_str());
        } else {
            ImGui::TextDisabled("Quartz");
        }

        ImGui::SameLine();

        ImGui::TextDisabled("|");

        ImGui::SameLine();

        const auto cursor = editor.GetCursorPosition();

        ImGui::TextDisabled("Ln %d, Col %d", cursor.mLine + 1, cursor.mColumn + 1);

        ImGui::SameLine();

        ImGui::TextDisabled("|");

        ImGui::SameLine();

        ImGui::TextDisabled("%d lines", editor.GetTotalLines());

        ImGui::EndChild();

        ImGui::EndChild();
    }

private:
    // =====================================================
    // SAVE
    // =====================================================

    static void saveFile(const AppState &state, TextEditor &editor)
    {
        if (state.currentFile.empty())
            return;

        FileManager::writeFile(state.currentFile, editor.GetText());
    }

    // =====================================================
    // CLIPBOARD
    // =====================================================

    static void pasteFromClipboard(TextEditor &editor, GLFWwindow *window)
    {
        if (!window)
            return;

        const char *clip = glfwGetClipboardString(window);

        if (clip && *clip)
            editor.InsertText(std::string(clip));
    }
};
