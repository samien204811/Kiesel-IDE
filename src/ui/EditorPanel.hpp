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
    static void render(const AppState &state, TextEditor &editor, GLFWwindow *window, float height)
    {
        ImGui::BeginChild("EditorPane", ImVec2(0, height), true);

        // ------------------------------------------------
        // EDITOR HEADER
        // ------------------------------------------------

        ImGui::BeginChild("EditorHeader", ImVec2(0, 66), false);

        const bool hasFile = !state.currentFile.empty();
        const std::string filename = hasFile ? state.currentFile.filename().string()
                                             : "No file open";

        // Active file tab
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.16f, 0.18f, 0.23f, 1.0f));

        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.20f, 0.23f, 0.29f, 1.0f));

        ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.20f, 0.23f, 0.29f, 1.0f));

        ImGui::Selectable(hasFile ? ("  " + filename + "  ").c_str() : "  No file open  ",
                          true,
                          0,
                          ImVec2(220.0f, 30.0f));

        ImGui::PopStyleColor(3);

        // Clipboard actions
        ImGui::SameLine();

        if (ImGui::SmallButton("Paste"))
            pasteFromClipboard(editor, window);

        ImGui::SameLine();

        if (ImGui::SmallButton("Copy"))
            editor.Copy();

        // Breadcrumb navigation
        ImGui::SetCursorPosY(39.0f);

        if (hasFile) {
            const std::string rootName = state.workDir.filename().empty()
                                             ? state.workDir.string()
                                             : state.workDir.filename().string();

            ImGui::TextDisabled("%s", rootName.c_str());
            ImGui::SameLine();

            std::filesystem::path relativePath = state.currentFile.lexically_relative(state.workDir);

            for (const auto &part : relativePath) {
                ImGui::TextDisabled(">");
                ImGui::SameLine();

                const std::string component = part.string();

                if (part == relativePath.filename())
                    ImGui::Text("%s", component.c_str());
                else
                    ImGui::TextDisabled("%s", component.c_str());

                ImGui::SameLine();
            }
        } else {
            ImGui::TextDisabled("Kiesel Workspace");
        }

        ImGui::EndChild();

        ImGui::Separator();

        // ------------------------------------------------
        // CODE EDITOR
        // ------------------------------------------------

        editor.Render("KieselEditor");

        // ------------------------------------------------
        // EDITOR CONTEXT MENU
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
