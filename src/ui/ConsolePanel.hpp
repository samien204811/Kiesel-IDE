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
        // Outer panel: fixed tab bar, no independent scrolling.
        ImGui::BeginChild("ConsolePane",
                          ImVec2(0, 0),
                          true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        // Bottom panel tabs
        renderTab(state, "Problems", AppState::BottomPanelTab::Problems);
        ImGui::SameLine(0.0f, 4.0f);

        renderTab(state, "Output", AppState::BottomPanelTab::Output);
        ImGui::SameLine(0.0f, 4.0f);

        renderTab(state, "Debug Console", AppState::BottomPanelTab::DebugConsole);
        ImGui::SameLine(0.0f, 4.0f);

        renderTab(state, "Terminal", AppState::BottomPanelTab::Terminal);
        ImGui::SameLine(0.0f, 4.0f);

        renderTab(state, "Simulation", AppState::BottomPanelTab::Simulation);

        ImGui::Separator();

        // Independent scrollable content area.
        ImGui::BeginChild("ConsoleContent", ImVec2(0.0f, 0.0f), false);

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
    // TAB BUTTON
    // ----------------------------------------------------

    static void renderTab(AppState &state, const char *label, AppState::BottomPanelTab tab)
    {
        const bool active = state.activeBottomTab == tab;

        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.20f, 0.23f, 0.29f, 1.0f));
        }

        ImGui::Selectable(label, active, 0, ImVec2(105.0f, 27.0f));

        if (active)
            ImGui::PopStyleColor();

        if (ImGui::IsItemClicked())
            state.activeBottomTab = tab;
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

        // ------------------------------------------------
        // FRAME NAVIGATION
        // ------------------------------------------------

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

        // ------------------------------------------------
        // TIMELINE
        // ------------------------------------------------

        int selectedFrame = static_cast<int>(state.currentFrame);

        if (ImGui::SliderInt("##SimulationTimeline", &selectedFrame, 0, lastFrame, "Frame %d")) {
            state.currentFrame = static_cast<std::size_t>(selectedFrame);
        }

        const auto &selected = result.trace[state.currentFrame];

        ImGui::Spacing();
        ImGui::Separator();

        // ------------------------------------------------
        // VARIABLE INSPECTOR
        // ------------------------------------------------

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

        // ------------------------------------------------
        // CHANGE SUMMARY
        // ------------------------------------------------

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

        if (ImGui::SmallButton("Copy All") && window) {
            glfwSetClipboardString(window, state.consoleLog.c_str());
        }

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
    // PROBLEMS PLACEHOLDER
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
    // TERMINAL PLACEHOLDER
    // ----------------------------------------------------

    static void renderTerminal()
    {
        ImGui::TextUnformatted("INTEGRATED TERMINAL");
        ImGui::Separator();

        ImGui::TextDisabled("The integrated terminal has not been implemented yet.");

        ImGui::TextDisabled("This panel will eventually support shell commands.");
    }
};
