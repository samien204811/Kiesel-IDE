#pragma once
#include "AppState.hpp"
#include "TextEditor.h"
#include "imgui.h"
#include <GLFW/glfw3.h>
#include <string>

class EditorPanel
{
public:
    static void render(const AppState &state, TextEditor &editor, GLFWwindow *window, float height)
    {
        ImGui::BeginChild("EditorPane", ImVec2(0, height), true);
        ImGui::Text("File: %s",
                    state.currentFile.empty() ? "(none)"
                                              : state.currentFile.filename().string().c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Paste")) {
            pasteFromClipboard(editor, window);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Copy")) {
            editor.Copy();
        }
        ImGui::Separator();

        editor.Render("KieselEditor");

        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            ImGui::OpenPopup("EditorContextMenu");
        }

        if (ImGui::BeginPopup("EditorContextMenu")) {
            if (ImGui::MenuItem("Cut")) {
                editor.Cut();
            }
            if (ImGui::MenuItem("Copy")) {
                editor.Copy();
            }
            if (ImGui::MenuItem("Paste")) {
                pasteFromClipboard(editor, window);
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Select All")) {
                editor.SelectAll();
            }
            ImGui::EndPopup();
        }

        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) {
            ImGuiIO &io = ImGui::GetIO();
            bool pasteShortcut = (io.KeySuper && ImGui::IsKeyPressed(ImGuiKey_V))
                                 || (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V));
            if (pasteShortcut) {
                pasteFromClipboard(editor, window);
            }
        }

        ImGui::EndChild();
    }

private:
    static void pasteFromClipboard(TextEditor &editor, GLFWwindow *window)
    {
        if (!window)
            return;
        const char *clip = glfwGetClipboardString(window);
        if (clip && *clip) {
            editor.InsertText(std::string(clip));
        }
    }
};