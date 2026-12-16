#pragma once

#include "AppState.hpp"
#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

class AIFSVisualizerPanel
{
private:
    // ----------------------------------------------------
    // LAYOUT + PALETTE
    // ----------------------------------------------------

    static constexpr float kPad = 16.0f;

    // Semantic colours. Everything else comes from the active ImGui theme.
    static ImVec4 accent() { return ImVec4(0.90f, 0.60f, 0.30f, 1.0f); }   // selection
    static ImVec4 positive() { return ImVec4(0.36f, 0.78f, 0.58f, 1.0f); } // changed / high
    static ImVec4 signal() { return ImVec4(0.45f, 0.68f, 0.95f, 1.0f); }   // integer series

    static ImVec4 withAlpha(ImVec4 c, float a)
    {
        c.w = a;
        return c;
    }

    static ImVec4 textColor(float alpha = 1.0f)
    {
        return withAlpha(ImGui::GetStyleColorVec4(ImGuiCol_Text), alpha);
    }

    // Push a colour toward white on dark themes and toward black on light ones
    static ImVec4 tint(const ImVec4 &c, float amount)
    {
        const float luma = 0.299f * c.x + 0.587f * c.y + 0.114f * c.z;
        const float target = luma < 0.5f ? 1.0f : 0.0f;
        return ImVec4(c.x + (target - c.x) * amount,
                      c.y + (target - c.y) * amount,
                      c.z + (target - c.z) * amount,
                      c.w);
    }

    static ImVec4 surface() { return tint(ImGui::GetStyleColorVec4(ImGuiCol_WindowBg), 0.035f); }
    static ImVec4 raised() { return tint(ImGui::GetStyleColorVec4(ImGuiCol_WindowBg), 0.075f); }
    static ImVec4 hairline() { return textColor(0.12f); }

    static ImU32 u32(const ImVec4 &c) { return ImGui::ColorConvertFloat4ToU32(c); }

    // ----------------------------------------------------
    // DATA HELPERS
    // ----------------------------------------------------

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

    // ----------------------------------------------------
    // SMALL UI HELPERS
    // ----------------------------------------------------

    static void sectionHeader(const char *title, const char *description)
    {
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        ImGui::TextDisabled("%s", title);
        ImGui::PushStyleColor(ImGuiCol_Text, textColor(0.62f));
        ImGui::TextWrapped("%s", description);
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
    }

    static void drawDot(const ImVec2 &center, float radius, const ImVec4 &color)
    {
        ImGui::GetWindowDrawList()->AddCircleFilled(center, radius, u32(color), 12);
    }

    // ----------------------------------------------------
    // FRAME CONTROLS
    // ----------------------------------------------------

    static void frameControls(AppState &state)
    {
        const auto &trace = state.simulation->trace;

        if (trace.empty())
            return;

        if (state.currentFrame >= trace.size())
            state.currentFrame = trace.size() - 1;

        const bool atFirst = state.currentFrame == 0;
        const bool atLast = state.currentFrame + 1 >= trace.size();

        constexpr float kButton = 28.0f;
        const float rowY = ImGui::GetCursorPosY();

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, textColor(0.07f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, textColor(0.14f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, textColor(0.20f));

        ImGui::BeginGroup();

        ImGui::BeginDisabled(atFirst);
        if (ImGui::Button("\xef\x81\x89##first", ImVec2(kButton, kButton)))
            state.firstFrame();
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::Button("\xef\x81\x88##prev", ImVec2(kButton, kButton)))
            state.previousFrame();
        ImGui::EndDisabled();

        ImGui::SameLine(0.0f, 4.0f);

        ImGui::BeginDisabled(atLast);
        if (ImGui::Button("\xef\x81\x91##next", ImVec2(kButton, kButton)))
            state.nextFrame();
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::Button("\xef\x81\x90##last", ImVec2(kButton, kButton)))
            state.lastFrame();
        ImGui::EndDisabled();

        ImGui::EndGroup();

        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);

        // Frame counter, right-aligned and vertically centred on the buttons
        char label[64];
        std::snprintf(label, sizeof(label), "Frame %zu / %zu", state.currentFrame, trace.size() - 1);

        ImGui::SameLine();
        ImGui::SetCursorPosX(
            std::max(ImGui::GetCursorPosX(),
                     ImGui::GetContentRegionMax().x - kPad - ImGui::CalcTextSize(label).x));
        ImGui::SetCursorPosY(rowY + (kButton - ImGui::GetTextLineHeight()) * 0.5f);
        ImGui::TextDisabled("%s", label);

        ImGui::SetCursorPosY(rowY + kButton + 10.0f);

        int selected = static_cast<int>(state.currentFrame);

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 6.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 14.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 7.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, textColor(0.06f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, textColor(0.09f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, textColor(0.12f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, accent());
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, tint(accent(), 0.15f));

        ImGui::SetNextItemWidth(-kPad);
        if (ImGui::SliderInt("##FrameSlider",
                             &selected,
                             0,
                             static_cast<int>(trace.size() - 1),
                             "Step %d")) {
            state.currentFrame = static_cast<std::size_t>(selected);
        }

        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(4);
    }

    // ----------------------------------------------------
    // STATE GRAPH
    // ----------------------------------------------------

    static void stateGraph(AppState &state)
    {
        const auto &trace = state.simulation->trace;

        if (trace.empty())
            return;

        sectionHeader("EXECUTION SEQUENCE",
                      "Each node is a recorded simulator frame. Select a node to inspect it.");

        constexpr float kNodeW = 136.0f;
        constexpr float kNodeH = 68.0f;
        constexpr float kGap = 48.0f;
        constexpr float kInset = 28.0f;
        constexpr float kCanvasH = 150.0f;

        const float graphWidth = std::max(ImGui::GetContentRegionAvail().x - kPad,
                                          2.0f * kInset
                                              + static_cast<float>(trace.size()) * (kNodeW + kGap)
                                              - kGap);

        ImGui::PushStyleColor(ImGuiCol_ChildBg, surface());
        ImGui::PushStyleColor(ImGuiCol_Border, hairline());
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

        ImGui::BeginChild("StateGraphCanvas",
                          ImVec2(-kPad, kCanvasH + 18.0f),
                          true,
                          ImGuiWindowFlags_HorizontalScrollbar);

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(graphWidth, kCanvasH));

        ImDrawList *draw = ImGui::GetWindowDrawList();
        ImFont *font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize();

        const float centerY = origin.y + kCanvasH * 0.5f + 6.0f;
        const ImU32 connector = u32(textColor(0.28f));

        for (std::size_t i = 0; i < trace.size(); ++i) {
            const float x = origin.x + kInset + static_cast<float>(i) * (kNodeW + kGap);

            const ImVec2 p1(x, centerY - kNodeH * 0.5f);
            const ImVec2 p2(x + kNodeW, centerY + kNodeH * 0.5f);

            const bool selected = i == state.currentFrame;

            // Transition arrow to the next frame
            if (i + 1 < trace.size()) {
                const float nextX = x + kNodeW + kGap;

                draw->AddLine(ImVec2(p2.x + 6.0f, centerY),
                              ImVec2(nextX - 8.0f, centerY),
                              connector,
                              1.5f);

                draw->AddTriangleFilled(ImVec2(nextX - 9.0f, centerY - 4.5f),
                                        ImVec2(nextX - 9.0f, centerY + 4.5f),
                                        ImVec2(nextX - 3.0f, centerY),
                                        connector);
            }

            // Click target
            ImGui::PushID(static_cast<int>(i));
            ImGui::SetCursorScreenPos(p1);
            ImGui::InvisibleButton("##node", ImVec2(kNodeW, kNodeH));
            const bool hovered = ImGui::IsItemHovered();
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
                state.currentFrame = i;
            if (hovered)
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::PopID();

            // Card
            ImVec4 fill = raised();
            if (selected) {
                fill.x = fill.x + (accent().x - fill.x) * 0.14f;
                fill.y = fill.y + (accent().y - fill.y) * 0.14f;
                fill.z = fill.z + (accent().z - fill.z) * 0.14f;
            } else if (hovered) {
                fill = tint(fill, 0.04f);
            }

            const ImVec4 border = selected ? accent()
                                           : (hovered ? textColor(0.30f) : textColor(0.14f));

            draw->AddRectFilled(p1, p2, u32(fill), 9.0f);
            draw->AddRect(p1, p2, u32(border), 9.0f, 0, selected ? 2.0f : 1.0f);

            // Content: small caption, large step number, change badge
            draw->AddText(font,
                          fontSize * 0.80f,
                          ImVec2(x + 14.0f, p1.y + 11.0f),
                          u32(textColor(0.50f)),
                          "STEP");

            const std::string number = std::to_string(trace[i].step);
            draw->AddText(font,
                          fontSize * 1.45f,
                          ImVec2(x + 14.0f, p1.y + 27.0f),
                          u32(textColor(0.95f)),
                          number.c_str());

            const std::size_t changes = trace[i].changedVariables.size();
            const std::string changeText = std::to_string(changes);
            const float changeW = ImGui::CalcTextSize(changeText.c_str()).x;
            const ImVec2 badge(p2.x - 14.0f - changeW, p2.y - 14.0f - fontSize);

            draw->AddText(badge,
                          u32(changes > 0 ? textColor(0.90f) : textColor(0.45f)),
                          changeText.c_str());
            draw->AddCircleFilled(ImVec2(badge.x - 9.0f, badge.y + fontSize * 0.5f),
                                  3.0f,
                                  u32(changes > 0 ? positive() : textColor(0.25f)),
                                  12);

            if (hovered) {
                ImGui::SetTooltip("Step %zu: %zu variable(s) changed", trace[i].step, changes);
            }

            if (i == 0) {
                draw->AddText(font,
                              fontSize * 0.80f,
                              ImVec2(x + 2.0f, p1.y - 22.0f),
                              u32(textColor(0.45f)),
                              "INITIAL STATE");
            }
        }

        ImGui::EndChild();

        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
    }

    // ----------------------------------------------------
    // VARIABLE TIMELINE
    // ----------------------------------------------------

    static void variableTimeline(AppState &state)
    {
        const auto &result = *state.simulation;
        const auto &trace = result.trace;

        if (trace.empty()) {
            ImGui::TextDisabled("No execution frames available.");
            return;
        }

        sectionHeader("VARIABLE HISTORY",
                      "Boolean variables use high/low signals. Integer variables use "
                      "normalized line charts. Click anywhere in the chart to select a frame.");

        constexpr float kLabelW = 176.0f;
        constexpr float kRightMargin = 28.0f;
        constexpr float kRowH = 88.0f;
        constexpr float kAxisH = 28.0f;
        constexpr float kMinSpacing = 30.0f; // keeps long traces readable; the canvas scrolls

        const float availableWidth = ImGui::GetContentRegionAvail().x - kPad;

        const float chartWidth = std::max({300.0f,
                                           availableWidth - kLabelW - kRightMargin,
                                           static_cast<float>(trace.size() - 1) * kMinSpacing});

        const float pointSpacing = trace.size() > 1
                                       ? chartWidth / static_cast<float>(trace.size() - 1)
                                       : 0.0f;

        const float totalWidth = kLabelW + chartWidth + kRightMargin;

        const float rowsHeight = std::max(100.0f,
                                          kRowH * static_cast<float>(result.variables.size()));
        const float totalHeight = kAxisH + rowsHeight;

        ImGui::PushStyleColor(ImGuiCol_ChildBg, surface());
        ImGui::PushStyleColor(ImGuiCol_Border, hairline());
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

        ImGui::BeginChild("VariableTimelineCanvas",
                          ImVec2(-kPad, -kPad),
                          true,
                          ImGuiWindowFlags_HorizontalScrollbar);

        const ImVec2 origin = ImGui::GetCursorScreenPos();

        ImGui::Dummy(ImVec2(std::max(totalWidth, availableWidth), totalHeight));

        ImDrawList *draw = ImGui::GetWindowDrawList();
        ImFont *font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize();
        const float smallSize = fontSize * 0.82f;

        const float chartLeft = origin.x + kLabelW;
        const float chartRight = chartLeft + chartWidth;
        const float rowsTop = origin.y + kAxisH;

        // Click anywhere in the chart area to select a frame
        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
            && trace.size() > 1) {
            const ImVec2 mouse = ImGui::GetIO().MousePos;

            if (mouse.x >= chartLeft - pointSpacing * 0.5f
                && mouse.x <= chartRight + pointSpacing * 0.5f && mouse.y >= origin.y
                && mouse.y <= origin.y + totalHeight) {
                const float relativeX = mouse.x - chartLeft;
                const auto picked = static_cast<std::size_t>(
                    std::max(0.0f, std::round(relativeX / pointSpacing)));

                state.currentFrame = std::min(picked, trace.size() - 1);
            }
        }

        // Axis: step numbers, thinned so labels never collide
        const std::size_t tickEvery = pointSpacing > 0.0f
                                          ? static_cast<std::size_t>(
                                                std::max(1.0f, std::ceil(48.0f / pointSpacing)))
                                          : 1;

        draw->AddLine(ImVec2(chartLeft, rowsTop),
                      ImVec2(chartRight, rowsTop),
                      u32(hairline()),
                      1.0f);

        for (std::size_t i = 0; i < trace.size(); i += tickEvery) {
            const float x = chartLeft + static_cast<float>(i) * pointSpacing;
            const std::string tick = std::to_string(trace[i].step);
            const float w = ImGui::CalcTextSize(tick.c_str()).x * (smallSize / fontSize);

            draw->AddLine(ImVec2(x, rowsTop - 4.0f), ImVec2(x, rowsTop), u32(textColor(0.30f)));
            draw->AddText(font,
                          smallSize,
                          ImVec2(x - w * 0.5f, origin.y + 5.0f),
                          u32(textColor(0.50f)),
                          tick.c_str());
        }

        draw->AddText(font,
                      smallSize,
                      ImVec2(origin.x + kPad, origin.y + 6.0f),
                      u32(textColor(0.45f)),
                      "VARIABLE");

        // Rows
        const std::size_t frameIndex = std::min(state.currentFrame, trace.size() - 1);

        for (std::size_t v = 0; v < result.variables.size(); ++v) {
            const auto &variable = result.variables[v];

            const float top = rowsTop + static_cast<float>(v) * kRowH;
            const float bottom = top + kRowH;

            if (v > 0) {
                draw->AddLine(ImVec2(origin.x, top),
                              ImVec2(origin.x + totalWidth, top),
                              u32(hairline()),
                              1.0f);
            }

            // Values + range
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

            // Label column: name, type, and the value at the selected frame
            draw->AddText(ImVec2(origin.x + kPad, top + 16.0f),
                          u32(textColor(0.92f)),
                          variable.name.c_str());

            draw->AddText(font,
                          smallSize,
                          ImVec2(origin.x + kPad, top + 38.0f),
                          u32(textColor(0.45f)),
                          variable.type.c_str());

            auto currentIt = trace[frameIndex].state.values.find(variable.name);
            if (currentIt != trace[frameIndex].state.values.end()) {
                const std::string now = kiesel::sim::valueToString(currentIt->second);
                draw->AddText(font,
                              smallSize,
                              ImVec2(origin.x + kPad, top + 56.0f),
                              u32(accent()),
                              ("= " + now).c_str());
            }

            // Chart geometry
            const float chartTop = top + 16.0f;
            const float chartBottom = bottom - 16.0f;
            const float chartHeight = chartBottom - chartTop;

            auto normalize = [&](float value) -> float {
                if (boolean)
                    return value > 0.5f ? 0.15f : 0.85f;

                if (maxValue != minValue)
                    return 0.85f - ((value - minValue) / (maxValue - minValue)) * 0.70f;

                return 0.5f;
            };

            // Guide lines (high / low)
            const float yHigh = chartTop + 0.15f * chartHeight;
            const float yLow = chartTop + 0.85f * chartHeight;

            if (boolean || maxValue != minValue) {
                draw->AddLine(ImVec2(chartLeft, yHigh),
                              ImVec2(chartRight, yHigh),
                              u32(textColor(0.06f)),
                              1.0f);
                draw->AddLine(ImVec2(chartLeft, yLow),
                              ImVec2(chartRight, yLow),
                              u32(textColor(0.10f)),
                              1.0f);

                char hi[32];
                char lo[32];
                if (boolean) {
                    std::snprintf(hi, sizeof(hi), "1");
                    std::snprintf(lo, sizeof(lo), "0");
                } else {
                    std::snprintf(hi, sizeof(hi), "%g", static_cast<double>(maxValue));
                    std::snprintf(lo, sizeof(lo), "%g", static_cast<double>(minValue));
                }

                const float hiW = ImGui::CalcTextSize(hi).x * (smallSize / fontSize);
                const float loW = ImGui::CalcTextSize(lo).x * (smallSize / fontSize);

                draw->AddText(font,
                              smallSize,
                              ImVec2(chartLeft - 10.0f - hiW, yHigh - smallSize * 0.5f),
                              u32(textColor(0.45f)),
                              hi);
                draw->AddText(font,
                              smallSize,
                              ImVec2(chartLeft - 10.0f - loW, yLow - smallSize * 0.5f),
                              u32(textColor(0.45f)),
                              lo);
            }

            // Series
            for (std::size_t i = 0; i < values.size(); ++i) {
                const float x = chartLeft + static_cast<float>(i) * pointSpacing;
                const float y = chartTop + normalize(values[i]) * chartHeight;

                const ImVec4 colorVec = boolean ? (values[i] > 0.5f ? positive() : textColor(0.45f))
                                                : signal();
                const ImU32 color = u32(colorVec);

                if (i > 0) {
                    const float previousY = chartTop + normalize(values[i - 1]) * chartHeight;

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

                if (i == state.currentFrame) {
                    draw->AddCircleFilled(ImVec2(x, y), 6.5f, u32(withAlpha(accent(), 0.25f)), 16);
                    draw->AddCircleFilled(ImVec2(x, y), 4.0f, color, 16);
                } else {
                    draw->AddCircleFilled(ImVec2(x, y), 2.5f, color, 12);
                }
            }
        }

        // Selected frame marker across the whole timeline
        const float selectedX = chartLeft + static_cast<float>(state.currentFrame) * pointSpacing;

        draw->AddLine(ImVec2(selectedX, rowsTop - 6.0f),
                      ImVec2(selectedX, origin.y + totalHeight),
                      u32(withAlpha(accent(), 0.75f)),
                      1.5f);

        draw->AddTriangleFilled(ImVec2(selectedX - 5.0f, rowsTop - 7.0f),
                                ImVec2(selectedX + 5.0f, rowsTop - 7.0f),
                                ImVec2(selectedX, rowsTop - 1.0f),
                                u32(accent()));

        ImGui::EndChild();

        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
    }

    // ----------------------------------------------------
    // VARIABLE INSPECTOR
    // ----------------------------------------------------

    static void variableInspector(AppState &state)
    {
        const auto &result = *state.simulation;
        const auto &trace = result.trace;

        if (trace.empty())
            return;

        const std::size_t frameIndex = std::min(state.currentFrame, trace.size() - 1);

        const auto &current = trace[frameIndex];

        const kiesel::sim::Frame *previous = frameIndex > 0 ? &trace[frameIndex - 1] : nullptr;

        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        ImGui::TextDisabled("SELECTED EXECUTION FRAME");
        ImGui::TextColored(accent(), "Step %zu", current.step);

        ImGui::SameLine(0.0f, 12.0f);
        ImGui::TextDisabled("%zu of %zu variables changed in this transition",
                            current.changedVariables.size(),
                            result.variables.size());

        ImGui::Dummy(ImVec2(0.0f, 8.0f));

        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(12.0f, 9.0f));
        ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, surface());
        ImGui::PushStyleColor(ImGuiCol_TableRowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, textColor(0.03f));
        ImGui::PushStyleColor(ImGuiCol_TableBorderLight, hairline());
        ImGui::PushStyleColor(ImGuiCol_TableBorderStrong, textColor(0.18f));

        if (ImGui::BeginTable("VariableInspectorTable",
                              4,
                              ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH
                                  | ImGuiTableFlags_BordersOuterH | ImGuiTableFlags_PadOuterX
                                  | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp,
                              ImVec2(-kPad, 0.0f))) {
            ImGui::TableSetupColumn("Variable", ImGuiTableColumnFlags_WidthStretch, 1.4f);
            ImGui::TableSetupColumn("Previous", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Current", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch, 1.0f);

            ImGui::TableHeadersRow();

            for (const auto &variable : result.variables) {
                auto currentIt = current.state.values.find(variable.name);

                if (currentIt == current.state.values.end())
                    continue;

                std::string previousValue = "\xe2\x80\x94"; // em dash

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
                    ImGui::TextColored(accent(), "%s", currentValue.c_str());
                else
                    ImGui::TextUnformatted(currentValue.c_str());

                ImGui::TableNextColumn();

                // Status: a dot plus a quiet label
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                drawDot(ImVec2(pos.x + 4.0f, pos.y + ImGui::GetTextLineHeight() * 0.5f),
                        3.5f,
                        changed ? positive() : textColor(0.25f));
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 16.0f);

                if (changed)
                    ImGui::TextColored(positive(), "CHANGED");
                else
                    ImGui::TextDisabled("UNCHANGED");
            }

            ImGui::EndTable();
        }

        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar();
    }

    // ----------------------------------------------------
    // BODY (called inside the padded content child)
    // ----------------------------------------------------

    static void renderBody(AppState &state, const std::filesystem::path &aifsFile)
    {
        // Title row with a live badge on the right
        ImGui::TextDisabled("KIESEL / AIFS EXECUTION VISUALIZER");

        const char *liveLabel = "LIVE TRACE";
        const float badgeWidth = ImGui::CalcTextSize(liveLabel).x + 16.0f;

        ImGui::SameLine();
        ImGui::SetCursorPosX(
            std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - kPad - badgeWidth));

        {
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            drawDot(ImVec2(pos.x + 3.0f, pos.y + ImGui::GetTextLineHeight() * 0.5f),
                    3.0f,
                    positive());
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 14.0f);
            ImGui::TextColored(positive(), "%s", liveLabel);
        }

        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 6.0f));

        if (!state.hasSimulation()) {
            ImGui::Dummy(ImVec2(0.0f, 10.0f));

            ImGui::TextColored(accent(), "No simulation trace available.");

            ImGui::PushStyleColor(ImGuiCol_Text, textColor(0.65f));
            ImGui::TextWrapped(
                "Run a Quartz (.qrz) or AIFS (.aifs) simulation to generate execution frames.");
            ImGui::PopStyleColor();

            if (!aifsFile.empty()) {
                ImGui::Dummy(ImVec2(0.0f, 6.0f));
                ImGui::TextDisabled("AIFS: %s", aifsFile.string().c_str());
            }

            return;
        }

        const auto &result = *state.simulation;

        if (result.trace.empty()) {
            ImGui::TextDisabled("The simulation returned no frames.");
            return;
        }

        if (state.currentFrame >= result.trace.size())
            state.currentFrame = result.trace.size() - 1;

        // System summary
        ImGui::Text("System: %s", result.systemName.c_str());

        ImGui::SameLine(0.0f, 12.0f);

        ImGui::TextDisabled("%zu variables  \xc2\xb7  %zu frames",
                            result.variables.size(),
                            result.trace.size());

        ImGui::Dummy(ImVec2(0.0f, 8.0f));

        frameControls(state);

        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(16.0f, 7.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 6.0f);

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

        ImGui::PopStyleVar(2);
    }

public:
    static void render(AppState &state, const std::filesystem::path &aifsFile)
    {
        ImGui::BeginChild("AIFSVisualizerContent", ImVec2(0.0f, 0.0f), false);

        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::Indent(kPad);

        renderBody(state, aifsFile);

        ImGui::Unindent(kPad);

        ImGui::EndChild();
    }
};