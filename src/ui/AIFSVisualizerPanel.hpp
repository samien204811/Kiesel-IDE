#pragma once

#include "AppState.hpp"
#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class AIFSVisualizerPanel
{
private:
    static constexpr ImVec4 Blue = ImVec4(0.35f, 0.70f, 1.0f, 1.0f);
    static constexpr ImVec4 Green = ImVec4(0.35f, 0.85f, 0.60f, 1.0f);
    static constexpr ImVec4 Orange = ImVec4(1.0f, 0.68f, 0.30f, 1.0f);
    static constexpr ImVec4 Red = ImVec4(1.0f, 0.40f, 0.40f, 1.0f);

    static float valueAsNumber(const kiesel::sim::Value &value)
    {
        if (const auto *boolean = std::get_if<bool>(&value))
            return *boolean ? 1.0f : 0.0f;

        if (const auto *integer = std::get_if<std::int64_t>(&value))
            return static_cast<float>(*integer);

        return 0.0f;
    }

    static bool isBoolean(const kiesel::sim::Value &value)
    {
        return std::holds_alternative<bool>(value);
    }

    static bool hasChanged(const kiesel::sim::Frame &frame, const std::string &name)
    {
        return std::find(frame.changedVariables.begin(), frame.changedVariables.end(), name)
               != frame.changedVariables.end();
    }

    static void frameControls(AppState &state)
    {
        const auto &trace = state.simulation->trace;

        if (trace.empty())
            return;

        if (state.currentFrame >= trace.size())
            state.currentFrame = trace.size() - 1;

        ImGui::BeginGroup();

        if (ImGui::Button("\xef\x81\x89##first")) // or your preferred UTF-8 icon hex
            state.firstFrame();

        ImGui::SameLine();

        if (ImGui::Button("\xef\x81\x88##prev"))
            state.previousFrame();

        ImGui::SameLine();

        if (ImGui::Button("\xef\x81\x91##next"))
            state.nextFrame();

        ImGui::SameLine();

        if (ImGui::Button("\xef\x81\x90##last"))
            state.lastFrame();

        ImGui::SameLine();

        ImGui::TextDisabled("Frame %zu / %zu", state.currentFrame, trace.size() - 1);

        ImGui::EndGroup();

        int selected = static_cast<int>(state.currentFrame);

        if (ImGui::SliderInt("##FrameSlider",
                             &selected,
                             0,
                             static_cast<int>(trace.size() - 1),
                             "Step %d")) {
            state.currentFrame = static_cast<std::size_t>(selected);
        }
    }

    static void stateGraph(AppState &state)
    {
        const auto &trace = state.simulation->trace;

        if (trace.empty())
            return;

        ImGui::TextDisabled("EXECUTION SEQUENCE");
        ImGui::TextWrapped(
            "Each node represents a recorded simulator frame. Select a node to inspect it.");

        const float nodeWidth = 112.0f;
        const float nodeHeight = 62.0f;
        const float spacing = 42.0f;

        const float availableWidth = ImGui::GetContentRegionAvail().x;
        const float graphWidth = std::max(availableWidth,
                                          40.0f + trace.size() * (nodeWidth + spacing));

        const float graphHeight = 180.0f;

        ImGui::BeginChild("StateGraphCanvas",
                          ImVec2(0, graphHeight),
                          true,
                          ImGuiWindowFlags_HorizontalScrollbar);

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 canvasSize(graphWidth, graphHeight);

        ImGui::Dummy(canvasSize);

        ImDrawList *draw = ImGui::GetWindowDrawList();

        const float centerY = origin.y + 75.0f;

        for (std::size_t i = 0; i < trace.size(); ++i) {
            const float x = origin.x + 20.0f + static_cast<float>(i) * (nodeWidth + spacing);

            const ImVec2 p1(x, centerY - nodeHeight * 0.5f);
            const ImVec2 p2(x + nodeWidth, centerY + nodeHeight * 0.5f);

            const bool selected = i == state.currentFrame;

            const ImU32 border = selected ? ImGui::GetColorU32(Green) : ImGui::GetColorU32(Blue);

            const ImU32 background = selected ? IM_COL32(40, 100, 75, 255)
                                              : IM_COL32(35, 43, 55, 255);

            // Draw transition to the next frame.
            if (i + 1 < trace.size()) {
                const float nextX = x + nodeWidth + spacing;

                draw->AddLine(ImVec2(p2.x, centerY),
                              ImVec2(nextX, centerY),
                              IM_COL32(150, 160, 175, 255),
                              2.0f);

                draw->AddTriangleFilled(ImVec2(nextX - 5.0f, centerY - 5.0f),
                                        ImVec2(nextX - 5.0f, centerY + 5.0f),
                                        ImVec2(nextX, centerY),
                                        IM_COL32(150, 160, 175, 255));
            }

            draw->AddRectFilled(p1, p2, background, 7.0f);
            draw->AddRect(p1, p2, border, 7.0f, 0, selected ? 3.0f : 1.5f);

            const std::string label = "STEP " + std::to_string(trace[i].step);
            draw->AddText(ImVec2(x + 12.0f, centerY - 17.0f),
                          IM_COL32(235, 240, 250, 255),
                          label.c_str());

            draw->AddText(ImVec2(x + 12.0f, centerY + 5.0f),
                          IM_COL32(160, 175, 195, 255),
                          std::to_string(trace[i].changedVariables.size())
                              .append(" changes")
                              .c_str());

            // Clickable node.
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(p1, p2)) {
                state.currentFrame = i;
            }
        }

        draw->AddText(ImVec2(origin.x + 20.0f, origin.y + 145.0f),
                      IM_COL32(145, 155, 170, 255),
                      "INITIAL STATE");

        ImGui::EndChild();
    }

    static void variableTimeline(AppState &state)
    {
        const auto &result = *state.simulation;
        const auto &trace = result.trace;

        if (trace.empty()) {
            ImGui::TextDisabled("No execution frames available.");
            return;
        }

        ImGui::TextDisabled("VARIABLE HISTORY");
        ImGui::TextWrapped("Boolean variables use high/low signals. Integer variables use "
                           "normalized line charts.");

        const float availableWidth = ImGui::GetContentRegionAvail().x;
        const float leftMargin = 150.0f;
        const float rightMargin = 20.0f;

        const float chartWidth = std::max(300.0f, availableWidth - leftMargin - rightMargin);

        const float pointSpacing = trace.size() > 1
                                       ? chartWidth / static_cast<float>(trace.size() - 1)
                                       : 0.0f;

        const float totalWidth = leftMargin + chartWidth + rightMargin;

        ImGui::BeginChild("VariableTimelineCanvas",
                          ImVec2(0, 0),
                          true,
                          ImGuiWindowFlags_HorizontalScrollbar);

        const float rowHeight = 76.0f;
        const float totalHeight = std::max(100.0f,
                                           rowHeight * static_cast<float>(result.variables.size()));

        const ImVec2 origin = ImGui::GetCursorScreenPos();

        ImGui::Dummy(ImVec2(std::max(totalWidth, availableWidth), totalHeight));

        ImDrawList *draw = ImGui::GetWindowDrawList();

        for (std::size_t v = 0; v < result.variables.size(); ++v) {
            const auto &variable = result.variables[v];

            const float top = origin.y + static_cast<float>(v) * rowHeight;
            const float bottom = top + rowHeight;

            draw->AddRectFilled(ImVec2(origin.x, top),
                                ImVec2(origin.x + totalWidth, bottom),
                                v % 2 == 0 ? IM_COL32(30, 35, 45, 255) : IM_COL32(35, 40, 50, 255));

            draw->AddText(ImVec2(origin.x + 10.0f, top + 12.0f),
                          IM_COL32(220, 225, 235, 255),
                          variable.name.c_str());

            draw->AddText(ImVec2(origin.x + 10.0f, top + 34.0f),
                          IM_COL32(135, 150, 170, 255),
                          variable.type.c_str());

            std::vector<float> values;
            values.reserve(trace.size());

            float minValue = 0.0f;
            float maxValue = 0.0f;
            bool firstValue = true;
            bool boolean = false;

            for (const auto &frame : trace) {
                auto it = frame.state.values.find(variable.name);

                if (it == frame.state.values.end()) {
                    values.push_back(0.0f);
                    continue;
                }

                const float value = valueAsNumber(it->second);

                if (firstValue) {
                    boolean = isBoolean(it->second);
                    minValue = maxValue = value;
                    firstValue = false;
                } else {
                    minValue = std::min(minValue, value);
                    maxValue = std::max(maxValue, value);
                }

                values.push_back(value);
            }

            const float chartLeft = origin.x + leftMargin;
            const float chartRight = chartLeft + chartWidth;

            const float chartTop = top + 12.0f;
            const float chartBottom = bottom - 12.0f;
            const float chartHeight = chartBottom - chartTop;

            draw->AddLine(ImVec2(chartLeft, chartBottom),
                          ImVec2(chartRight, chartBottom),
                          IM_COL32(75, 85, 100, 255));

            for (std::size_t i = 0; i < values.size(); ++i) {
                float normalized = 0.5f;

                if (boolean) {
                    normalized = values[i] > 0.5f ? 0.15f : 0.85f;
                } else if (maxValue != minValue) {
                    normalized = 0.85f - ((values[i] - minValue) / (maxValue - minValue)) * 0.70f;
                }

                const float x = chartLeft + static_cast<float>(i) * pointSpacing;

                const float y = chartTop + normalized * chartHeight;

                const ImU32 color = boolean ? (values[i] > 0.5f ? IM_COL32(80, 210, 145, 255)
                                                                : IM_COL32(110, 145, 175, 255))
                                            : IM_COL32(90, 170, 255, 255);

                if (i > 0) {
                    float previousNormalized = 0.5f;

                    if (boolean) {
                        previousNormalized = values[i - 1] > 0.5f ? 0.15f : 0.85f;
                    } else if (maxValue != minValue) {
                        previousNormalized = 0.85f
                                             - ((values[i - 1] - minValue) / (maxValue - minValue))
                                                   * 0.70f;
                    }

                    const float previousY = chartTop + previousNormalized * chartHeight;

                    if (boolean) {
                        draw->AddLine(ImVec2(x - pointSpacing, previousY),
                                      ImVec2(x, previousY),
                                      color,
                                      2.0f);

                        draw->AddLine(ImVec2(x, previousY), ImVec2(x, y), color, 2.0f);
                    } else {
                        draw->AddLine(ImVec2(x - pointSpacing, previousY),
                                      ImVec2(x, y),
                                      color,
                                      2.0f);
                    }
                }

                draw->AddCircleFilled(ImVec2(x, y), i == state.currentFrame ? 4.5f : 2.5f, color);
            }

            // Selected frame marker.
            const float selectedX = chartLeft
                                    + static_cast<float>(state.currentFrame) * pointSpacing;

            draw->AddLine(ImVec2(selectedX, chartTop - 5.0f),
                          ImVec2(selectedX, chartBottom + 5.0f),
                          IM_COL32(255, 190, 80, 220),
                          1.5f);

            // Click anywhere in the chart row to select a frame.
            const ImVec2 mouse = ImGui::GetIO().MousePos;

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && mouse.x >= chartLeft
                && mouse.x <= chartRight && mouse.y >= top && mouse.y <= bottom
                && trace.size() > 1) {
                const float relativeX = mouse.x - chartLeft;

                const auto selected = static_cast<std::size_t>(std::round(relativeX / pointSpacing));

                state.currentFrame = std::min(selected, trace.size() - 1);
            }
        }

        ImGui::EndChild();
    }

    static void variableInspector(AppState &state)
    {
        const auto &result = *state.simulation;
        const auto &trace = result.trace;

        if (trace.empty())
            return;

        const std::size_t frameIndex = std::min(state.currentFrame, trace.size() - 1);

        const auto &current = trace[frameIndex];

        const kiesel::sim::Frame *previous = frameIndex > 0 ? &trace[frameIndex - 1] : nullptr;

        ImGui::TextDisabled("SELECTED EXECUTION FRAME");
        ImGui::Text("Step %zu", current.step);

        ImGui::Separator();

        if (ImGui::BeginTable("VariableInspectorTable",
                              4,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg
                                  | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Variable");
            ImGui::TableSetupColumn("Previous");
            ImGui::TableSetupColumn("Current");
            ImGui::TableSetupColumn("Status");

            ImGui::TableHeadersRow();

            for (const auto &variable : result.variables) {
                auto currentIt = current.state.values.find(variable.name);

                if (currentIt == current.state.values.end())
                    continue;

                std::string previousValue = "—";

                if (previous) {
                    auto previousIt = previous->state.values.find(variable.name);

                    if (previousIt != previous->state.values.end())
                        previousValue = kiesel::sim::valueToString(previousIt->second);
                }

                const std::string currentValue = kiesel::sim::valueToString(currentIt->second);

                const bool changed = hasChanged(current, variable.name);

                ImGui::TableNextRow();

                ImGui::TableNextColumn();
                ImGui::TextUnformatted(variable.name.c_str());

                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", previousValue.c_str());

                ImGui::TableNextColumn();

                if (changed)
                    ImGui::TextColored(Orange, "%s", currentValue.c_str());
                else
                    ImGui::TextUnformatted(currentValue.c_str());

                ImGui::TableNextColumn();

                if (changed)
                    ImGui::TextColored(Green, "CHANGED");
                else
                    ImGui::TextDisabled("UNCHANGED");
            }

            ImGui::EndTable();
        }

        ImGui::Spacing();

        ImGui::TextDisabled("%zu variables changed in this transition.",
                            current.changedVariables.size());
    }

public:
    static void render(AppState &state, const std::filesystem::path &aifsFile)
    {
        ImGui::BeginChild("AIFSVisualizerContent", ImVec2(0, 0), false);

        ImGui::TextDisabled("KIESEL / AIFS EXECUTION VISUALIZER");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        ImGui::TextColored(Green, "LIVE TRACE");

        ImGui::Separator();

        if (!state.hasSimulation()) {
            ImGui::Spacing();

            ImGui::TextColored(Orange, "No simulation trace available.");

            ImGui::TextWrapped("Compile and run your Quartz program to generate execution frames.");

            if (!aifsFile.empty())
                ImGui::TextDisabled("AIFS: %s", aifsFile.string().c_str());

            ImGui::EndChild();
            return;
        }

        const auto &result = *state.simulation;

        if (result.trace.empty()) {
            ImGui::TextDisabled("The simulation returned no frames.");
            ImGui::EndChild();
            return;
        }

        if (state.currentFrame >= result.trace.size())
            state.currentFrame = result.trace.size() - 1;

        ImGui::Text("System: %s", result.systemName.c_str());

        ImGui::SameLine();

        ImGui::TextDisabled("| %zu variables | %zu frames",
                            result.variables.size(),
                            result.trace.size());

        frameControls(state);

        ImGui::Separator();

        if (ImGui::BeginTabBar("AIFSVisualizationTabs")) {
            if (ImGui::BeginTabItem("State Graph")) {
                stateGraph(state);
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Timeline")) {
                variableTimeline(state);
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Variables")) {
                variableInspector(state);
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        ImGui::EndChild();
    }
};
