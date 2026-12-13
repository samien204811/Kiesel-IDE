#pragma once

#include "AppState.hpp"
#include "TextEditor.h"
#include "imgui.h"

#include <GLFW/glfw3.h>
#include <filesystem>
#include <string>

class EditorPanel
{
public:
    static void render(const AppState &state,
                       TextEditor &editor,
                       GLFWwindow *window,
                       float height,
                       ImFont *editorFont)
    {
        ImGui::BeginChild("EditorPane", ImVec2(0, height), true);

        const bool hasFile = !state.currentFile.empty();

        const std::string filename = hasFile ? state.currentFile.filename().string()
                                             : "No file open";

        // ------------------------------------------------
        // EDITOR HEADER
        // ------------------------------------------------

        ImGui::BeginChild("EditorHeader", ImVec2(0, 68), false);

        // First row: active file and actions
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10, 7));

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.18f, 0.23f, 1.0f));

        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.25f, 0.31f, 1.0f));

        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.25f, 0.28f, 0.34f, 1.0f));

        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s", filename.c_str());

        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 230.0f);

        if (ImGui::SmallButton("Copy"))
            editor.Copy();

        ImGui::SameLine();

        if (ImGui::SmallButton("Paste"))
            pasteFromClipboard(editor, window);

        ImGui::SameLine();

        if (ImGui::SmallButton("Select All"))
            editor.SelectAll();

        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();

        // Second row: breadcrumbs
        if (hasFile) {
            const std::string rootName = state.workDir.filename().empty()
                                             ? state.workDir.string()
                                             : state.workDir.filename().string();

            ImGui::TextDisabled("%s", rootName.c_str());

            const auto relativePath = state.currentFile.lexically_relative(state.workDir);

            for (const auto &part : relativePath) {
                ImGui::SameLine();
                ImGui::TextDisabled(">");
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

        ImGui::Separator();

        // ------------------------------------------------
        // CODE EDITOR
        // ------------------------------------------------

        if (editorFont)
            ImGui::PushFont(editorFont);

        editor.Render("KieselEditor");

        if (editorFont)
            ImGui::PopFont();

        // ------------------------------------------------
        // CONTEXT MENU
        // ------------------------------------------------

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

        // ------------------------------------------------
        // KEYBOARD SHORTCUTS
        // ------------------------------------------------

        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) {
            ImGuiIO &io = ImGui::GetIO();

            const bool pasteShortcut = (io.KeySuper && ImGui::IsKeyPressed(ImGuiKey_V))
                                       || (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V));

            if (pasteShortcut)
                pasteFromClipboard(editor, window);
        }

        ImGui::EndChild();
    }

private:
    static void pasteFromClipboard(TextEditor &editor, GLFWwindow *window)
    {
        if (!window)
            return;

        const char *clip = glfwGetClipboardString(window);

        if (clip && *clip)
            editor.InsertText(std::string(clip));
    }
};
