#pragma once
#include "AppState.hpp"
#include "imgui.h"
#include <GLFW/glfw3.h>
#include <string>

class ConsolePanel
{
public:
    static void render(AppState &state, GLFWwindow *window)
    {
        ImGui::BeginChild("ConsolePane", ImVec2(0, 0), true);
        if (ImGui::SmallButton("Clear")) {
            state.clearLog();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Copy All")) {
            if (window) {
                glfwSetClipboardString(window, state.consoleLog.c_str());
            }
        }
        ImGui::SameLine();
        ImGui::TextUnformatted("Toolchain Console");
        ImGui::Separator();

        // ImGui::InputTextMultiline expects a mutable buffer; pass a working copy
        // while ImGuiInputTextFlags_ReadOnly prevents editing.
        std::string buffer = state.consoleLog;
        buffer.push_back('\0');

        ImVec2 avail = ImGui::GetContentRegionAvail();
        ImGui::InputTextMultiline("##ConsoleOutput",
                                  buffer.data(),
                                  buffer.size(),
                                  avail,
                                  ImGuiInputTextFlags_ReadOnly);

        ImGui::EndChild();
    }
};