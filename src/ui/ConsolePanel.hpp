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
        ImGui::BeginChild("ConsolePane", ImVec2(0, 0), true);

        // ====================================================
        // SIMULATION DEBUGGER
        // ====================================================

        ImGui::TextUnformatted("Kiesel Simulation Debugger");
        ImGui::Separator();

        if (state.hasSimulation()) {
            const auto &result = *state.simulation;

            const int lastFrame = static_cast<int>(result.trace.size() - 1);

            state.currentFrame = std::min(state.currentFrame, static_cast<std::size_t>(lastFrame));

            const auto &frame = result.trace[state.currentFrame];

            // Frame navigation
            if (ImGui::Button("|<")) {
                state.firstFrame();
            }

            ImGui::SameLine();

            if (ImGui::Button("< Previous")) {
                state.previousFrame();
            }

            ImGui::SameLine();

            if (ImGui::Button("Next >")) {
                state.nextFrame();
            }

            ImGui::SameLine();

            if (ImGui::Button(">|")) {
                state.lastFrame();
            }

            ImGui::SameLine();

            ImGui::Text("Frame %zu / %d", state.currentFrame, lastFrame);

            // Timeline slider
            int selectedFrame = static_cast<int>(state.currentFrame);

            if (ImGui::SliderInt("##SimulationTimeline", &selectedFrame, 0, lastFrame, "Frame %d")) {
                state.currentFrame = static_cast<std::size_t>(selectedFrame);
            }

            // Refresh reference after timeline interaction
            const auto &selected = result.trace[state.currentFrame];

            ImGui::Spacing();
            ImGui::TextUnformatted("Variable Inspector");

            if (ImGui::BeginTable("VariableInspector",
                                  4,
                                  ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg
                                      | ImGuiTableFlags_Resizable
                                      | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Variable");
                ImGui::TableSetupColumn("Previous");
                ImGui::TableSetupColumn("Current");
                ImGui::TableSetupColumn("Status");

                ImGui::TableHeadersRow();

                for (const auto &variable : result.variables) {
                    auto current = selected.state.values.find(variable.name);

                    if (current == selected.state.values.end())
                        continue;

                    bool changed = std::find(selected.changedVariables.begin(),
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

            // Changed-variable summary
            ImGui::Spacing();

            ImGui::Text("Changed variables: %zu", selected.changedVariables.size());

            if (!selected.changedVariables.empty()) {
                for (const auto &name : selected.changedVariables) {
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "%s", name.c_str());
                }
            }

        } else {
            ImGui::TextDisabled("No successful simulation available. Press Simulate or F5.");
        }

        // ====================================================
        // CONSOLE
        // ====================================================

        ImGui::Spacing();
        ImGui::Separator();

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

        std::string buffer = state.consoleLog;
        buffer.push_back('\0');

        ImVec2 available = ImGui::GetContentRegionAvail();

        ImGui::InputTextMultiline("##ConsoleOutput",
                                  buffer.data(),
                                  buffer.size(),
                                  available,
                                  ImGuiInputTextFlags_ReadOnly);

        ImGui::EndChild();
    }
};
