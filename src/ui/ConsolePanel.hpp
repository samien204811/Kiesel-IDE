#pragma once

#include "AppState.hpp"
#include "imgui.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <string>

class ConsolePanel
{
public:
    static void render(AppState &state, GLFWwindow *window)
    {
        ImGui::BeginChild("ConsolePane",
                          ImVec2(0, 0),
                          true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        renderTabBar(state);

        ImGui::Separator();

        ImGui::BeginChild("ConsoleContent", ImVec2(0, 0), false);

        switch (state.activeBottomTab) {
        case AppState::BottomPanelTab::Simulation:
            renderSimulation(state);
            break;

        case AppState::BottomPanelTab::Output:
            renderConsoleLog(state, window, "Toolchain Output");
            break;

        case AppState::BottomPanelTab::DebugConsole:
            renderConsoleLog(state, window, "Debug Console");
            break;

        case AppState::BottomPanelTab::Problems:
            renderProblems();
            break;

        case AppState::BottomPanelTab::Terminal:
            renderTerminal();
            break;
        }

        ImGui::EndChild();
        ImGui::EndChild();
    }

private:
    // ----------------------------------------------------
    // TAB BAR
    // ----------------------------------------------------

    static void renderTabBar(AppState &state)
    {
        const float tabHeight = 34.0f;

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f, 0.0f));

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));

        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.21f, 0.26f, 1.0f));

        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.24f, 0.30f, 1.0f));

        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));

        renderTab(state, "Problems", AppState::BottomPanelTab::Problems, 88.0f, tabHeight);
        ImGui::SameLine(0, 3);

        renderTab(state, "Output", AppState::BottomPanelTab::Output, 75.0f, tabHeight);
        ImGui::SameLine(0, 3);

        renderTab(state, "Debug Console", AppState::BottomPanelTab::DebugConsole, 125.0f, tabHeight);
        ImGui::SameLine(0, 3);

        renderTab(state, "Terminal", AppState::BottomPanelTab::Terminal, 82.0f, tabHeight);
        ImGui::SameLine(0, 3);

        renderTab(state, "Simulation", AppState::BottomPanelTab::Simulation, 100.0f, tabHeight);

        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(3);
    }

    // ----------------------------------------------------
    // INDIVIDUAL TAB
    // ----------------------------------------------------

    static void renderTab(
        AppState &state, const char *label, AppState::BottomPanelTab tab, float width, float height)
    {
        const bool active = state.activeBottomTab == tab;

        const ImVec2 position = ImGui::GetCursorScreenPos();

        ImGui::PushID(static_cast<int>(tab));

        // Keep the text vertically centred.
        const ImVec2 textSize = ImGui::CalcTextSize(label);

        const float verticalPadding = (height - textSize.y) * 0.5f;

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f, verticalPadding));

        ImGui::PushStyleColor(ImGuiCol_Text,
                              active ? ImVec4(0.92f, 0.95f, 1.0f, 1.0f)
                                     : ImVec4(0.60f, 0.65f, 0.73f, 1.0f));

        ImGui::Button(label, ImVec2(width, height));

        if (ImGui::IsItemClicked())
            state.activeBottomTab = tab;

        // Active tab underline.
        if (active) {
            ImDrawList *draw = ImGui::GetWindowDrawList();

            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();

            draw->AddRectFilled(ImVec2(min.x + 9.0f, max.y - 2.0f),
                                ImVec2(max.x - 9.0f, max.y),
                                IM_COL32(80, 165, 245, 255),
                                2.0f);
        }

        ImGui::PopStyleColor();
        ImGui::PopStyleVar();

        ImGui::PopID();
    }

    // ----------------------------------------------------
    // SIMULATION DEBUGGER
    // ----------------------------------------------------

    static void renderSimulation(AppState &state)
    {
        ImGui::TextUnformatted("Kiesel Simulation Debugger");
        ImGui::Separator();

        if (!state.hasSimulation()) {
            ImGui::TextDisabled("No successful simulation available. Press Simulate or F5.");
            return;
        }

        const auto &result = *state.simulation;

        if (result.trace.empty()) {
            ImGui::TextDisabled("The simulation contains no execution frames.");
            return;
        }

        const int lastFrame = static_cast<int>(result.trace.size() - 1);

        state.currentFrame = std::min(state.currentFrame, static_cast<std::size_t>(lastFrame));

        if (ImGui::Button("|<"))
            state.firstFrame();

        ImGui::SameLine();

        if (ImGui::Button("< Previous"))
            state.previousFrame();

        ImGui::SameLine();

        if (ImGui::Button("Next >"))
            state.nextFrame();

        ImGui::SameLine();

        if (ImGui::Button(">|"))
            state.lastFrame();

        ImGui::SameLine();

        ImGui::Text("Frame %zu / %d", state.currentFrame, lastFrame);

        int selectedFrame = static_cast<int>(state.currentFrame);

        if (ImGui::SliderInt("##SimulationTimeline", &selectedFrame, 0, lastFrame, "Frame %d")) {
            state.currentFrame = static_cast<std::size_t>(selectedFrame);
        }

        const auto &selected = result.trace[state.currentFrame];

        ImGui::Spacing();
        ImGui::Separator();

        ImGui::TextUnformatted("VARIABLE INSPECTOR");

        if (ImGui::BeginTable("VariableInspector",
                              4,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg
                                  | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Variable");
            ImGui::TableSetupColumn("Previous");
            ImGui::TableSetupColumn("Current");
            ImGui::TableSetupColumn("Status");

            ImGui::TableHeadersRow();

            for (const auto &variable : result.variables) {
                auto current = selected.state.values.find(variable.name);

                if (current == selected.state.values.end())
                    continue;

                const bool changed = std::find(selected.changedVariables.begin(),
                                               selected.changedVariables.end(),
                                               variable.name)
                                     != selected.changedVariables.end();

                std::string previousValue = "—";

                if (state.currentFrame > 0) {
                    const auto &previous = result.trace[state.currentFrame - 1];

                    auto previousIt = previous.state.values.find(variable.name);

                    if (previousIt != previous.state.values.end()) {
                        previousValue = kiesel::sim::valueToString(previousIt->second);
                    }
                }

                const std::string currentValue = kiesel::sim::valueToString(current->second);

                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(variable.name.c_str());

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(previousValue.c_str());

                ImGui::TableSetColumnIndex(2);

                if (changed) {
                    ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f),
                                       "%s",
                                       currentValue.c_str());
                } else {
                    ImGui::TextUnformatted(currentValue.c_str());
                }

                ImGui::TableSetColumnIndex(3);

                if (changed) {
                    ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "CHANGED");
                } else {
                    ImGui::TextDisabled("Unchanged");
                }
            }

            ImGui::EndTable();
        }

        ImGui::Spacing();

        ImGui::Text("Changed variables: %zu", selected.changedVariables.size());

        for (const auto &name : selected.changedVariables) {
            ImGui::SameLine();

            ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "%s", name.c_str());
        }
    }

    // ----------------------------------------------------
    // OUTPUT / DEBUG CONSOLE
    // ----------------------------------------------------

    static void renderConsoleLog(AppState &state, GLFWwindow *window, const char *title)
    {
        if (ImGui::SmallButton("Clear"))
            state.clearLog();

        ImGui::SameLine();

        if (ImGui::SmallButton("Copy All") && window)
            glfwSetClipboardString(window, state.consoleLog.c_str());

        ImGui::SameLine();

        ImGui::TextDisabled("%s", title);

        ImGui::Separator();

        std::string buffer = state.consoleLog;
        buffer.push_back('\0');

        const ImVec2 available = ImGui::GetContentRegionAvail();

        ImGui::InputTextMultiline("##ConsoleOutput",
                                  buffer.data(),
                                  buffer.size(),
                                  available,
                                  ImGuiInputTextFlags_ReadOnly);
    }

    // ----------------------------------------------------
    // PROBLEMS
    // ----------------------------------------------------

    static void renderProblems()
    {
        ImGui::TextUnformatted("PROBLEMS");
        ImGui::Separator();

        ImGui::TextDisabled("No problem collection is connected yet.");

        ImGui::Spacing();

        ImGui::BulletText("Compiler diagnostics will appear here.");
        ImGui::BulletText("Quartz parsing errors will appear here.");
        ImGui::BulletText("Simulation errors will appear here.");
    }

    // ----------------------------------------------------
    // TERMINAL
    // ----------------------------------------------------

    static void renderTerminal()
    {
        ImGui::TextUnformatted("INTEGRATED TERMINAL");
        ImGui::Separator();

        ImGui::TextDisabled("The integrated terminal has not been implemented yet.");

        ImGui::TextDisabled("This panel will eventually support shell commands.");
    }
};
