#pragma once

#include "AppState.hpp"
#include "ProblemsPanel.hpp"
#include "TerminalPanel.hpp"
#include "imgui.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <string_view>
#include <string>

class ConsolePanel {
public:
    static void render(AppState &state, GLFWwindow *window) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, surface());
        ImGui::PushStyleColor(ImGuiCol_Border, hairline());
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);

        ImGui::BeginChild("ConsolePane",
                          ImVec2(0, 0),
                          true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);

        renderTabBar(state);

        // Hairline under the tab strip (replaces the default heavy separator)
        {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float w = ImGui::GetContentRegionAvail().x;
            ImGui::GetWindowDrawList()->AddLine(p, ImVec2(p.x + w, p.y), u32(hairline()), 1.0f);
            ImGui::Dummy(ImVec2(0.0f, 1.0f));
        }

        ImGui::BeginChild("ConsoleContent", ImVec2(0, 0), false);

        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        ImGui::Indent(kPad);

        switch (state.activeBottomTab) {
            case AppState::BottomPanelTab::Simulation:
                renderSimulation(state);
                break;

            case AppState::BottomPanelTab::Output:
                renderConsoleLog(state, window, "Toolchain Output");
                break;

            case AppState::BottomPanelTab::DebugConsole:
                renderDebugConsole();
                break;

            case AppState::BottomPanelTab::Problems:
                renderProblems(state);
                break;

            case AppState::BottomPanelTab::Terminal:
                renderTerminal();
                break;
        }

        ImGui::Unindent(kPad);

        ImGui::EndChild();
        ImGui::EndChild();
    }

private:
    // ----------------------------------------------------
    // LAYOUT + PALETTE
    // ----------------------------------------------------

    static constexpr float kPad = 16.0f;
    static constexpr float kTabHeight = 36.0f;

    static ImVec4 accent() { return {0.26f, 0.59f, 0.98f, 1.0f}; } // selection
    static ImVec4 positive() { return {0.36f, 0.78f, 0.58f, 1.0f}; } // changed

    static ImVec4 consoleLineColor(std::string_view line) {
        if (line.find("error") != std::string_view::npos ||
            line.find("Error") != std::string_view::npos ||
            line.find("ERROR") != std::string_view::npos ||
            line.find("failed") != std::string_view::npos ||
            line.find("Failed") != std::string_view::npos ||
            line.find("FAILED") != std::string_view::npos) {
            return {0.95f, 0.38f, 0.38f, 1.0f};
        }

        if (line.find("warning") != std::string_view::npos ||
            line.find("Warning") != std::string_view::npos ||
            line.find("WARNING") != std::string_view::npos) {
            return {0.95f, 0.72f, 0.35f, 1.0f};
        }

        if (line.find("success") != std::string_view::npos ||
            line.find("Success") != std::string_view::npos ||
            line.find("successful") != std::string_view::npos ||
            line.find("completed") != std::string_view::npos) {
            return positive();
        }

        if (line.find("info") != std::string_view::npos ||
            line.find("Info") != std::string_view::npos) {
            return accent();
        }

        return textColor(0.86f);
    }

    static ImVec4 withAlpha(ImVec4 c, float a) {
        c.w = a;
        return c;
    }

    static ImVec4 textColor(float alpha = 1.0f) {
        return withAlpha(ImGui::GetStyleColorVec4(ImGuiCol_Text), alpha);
    }

    // Push a colour toward white on dark themes and toward black on light ones
    static ImVec4 tint(const ImVec4 &c, float amount) {
        const float luma = 0.299f * c.x + 0.587f * c.y + 0.114f * c.z;
        const float target = luma < 0.5f ? 1.0f : 0.0f;
        return {
            c.x + (target - c.x) * amount,
            c.y + (target - c.y) * amount,
            c.z + (target - c.z) * amount,
            c.w
        };
    }

    static ImVec4 surface() { return tint(ImGui::GetStyleColorVec4(ImGuiCol_WindowBg), 0.020f); }
    static ImVec4 hairline() { return textColor(0.12f); }
    static ImU32 u32(const ImVec4 &c) { return ImGui::ColorConvertFloat4ToU32(c); }

    static void sectionLabel(const char *text) {
        ImGui::TextDisabled("%s", text);
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
    }

    // Quiet text button used for Clear / Copy All
    static bool quietButton(const char *label) {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 4.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, textColor(0.06f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, textColor(0.12f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, textColor(0.18f));

        const bool clicked = ImGui::Button(label);

        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);
        return clicked;
    }

    // ----------------------------------------------------
    // TAB BAR
    // ----------------------------------------------------

    static void renderTabBar(AppState &state) {
        const float rowStartY = ImGui::GetCursorPosY();

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, textColor(0.06f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, textColor(0.10f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));

        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + kPad - 14.0f);

        renderTab(state, "Problems", AppState::BottomPanelTab::Problems);
        ImGui::SameLine();

        renderTab(state, "Output", AppState::BottomPanelTab::Output);
        ImGui::SameLine();

        renderTab(state, "Debug Console", AppState::BottomPanelTab::DebugConsole);
        ImGui::SameLine();

        renderTab(state, "Terminal", AppState::BottomPanelTab::Terminal);
        ImGui::SameLine();

        renderTab(state, "Simulation", AppState::BottomPanelTab::Simulation);

        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(3);

        // Right-aligned VS Code-style close/toggle button
        constexpr float kCloseSize = 24.0f;
        const float closeX = ImGui::GetWindowContentRegionMax().x - kPad - kCloseSize;
        const float closeY = rowStartY + (kTabHeight - kCloseSize) * 0.5f;

        ImGui::SameLine();
        ImGui::SetCursorPos(ImVec2(std::max(ImGui::GetCursorPosX() + 8.0f, closeX), closeY));

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, textColor(0.08f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, textColor(0.14f));
        ImGui::PushStyleColor(ImGuiCol_Text, textColor(0.75f));


        // FontAwesome chevron-down (\xef\x81\xb8) — fallback to "v" if your icon font omits it
        if (ImGui::Button("\xef\x81\xb8##ToggleBottomPanel", ImVec2(kCloseSize, kCloseSize))) {
            state.showBottomPanel = !state.showBottomPanel;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Toggle Panel");
        }

        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(3);

        // Keep cursor below the full tab strip height so the hairline aligns cleanly
        ImGui::SetCursorPosY(rowStartY + kTabHeight);
    }

    // ----------------------------------------------------
    // INDIVIDUAL TAB
    // ----------------------------------------------------

    static void renderTab(AppState &state, const char *label, AppState::BottomPanelTab tab) {
        const bool active = state.activeBottomTab == tab;

        ImGui::PushID(static_cast<int>(tab));

        // Width follows the label, so spacing is even whatever the text is
        const ImVec2 textSize = ImGui::CalcTextSize(label);
        const float width = textSize.x + 28.0f;
        const float verticalPadding = (kTabHeight - textSize.y) * 0.5f;

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14.0f, verticalPadding));
        ImGui::PushStyleColor(ImGuiCol_Text, active ? textColor(0.96f) : textColor(0.55f));

        ImGui::Button(label, ImVec2(width, kTabHeight));

        if (ImGui::IsItemClicked())
            state.activeBottomTab = tab;

        // Active tab underline in the accent colour
        if (active) {
            ImDrawList *draw = ImGui::GetWindowDrawList();

            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();

            draw->AddRectFilled(ImVec2(min.x + 10.0f, max.y - 2.0f),
                                ImVec2(max.x - 10.0f, max.y),
                                u32(accent()),
                                1.0f);
        }

        ImGui::PopStyleColor();
        ImGui::PopStyleVar();

        ImGui::PopID();
    }

    // ----------------------------------------------------
    // SIMULATION DEBUGGER
    // ----------------------------------------------------

    static void renderSimulation(AppState &state) {
        ImGui::TextUnformatted("Kiesel Simulation Debugger");
        ImGui::Dummy(ImVec2(0.0f, 6.0f));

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

        // ---- Transport controls ----
        constexpr float kButton = 28.0f;
        const float rowY = ImGui::GetCursorPosY();

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, textColor(0.07f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, textColor(0.14f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, textColor(0.20f));

        if (ImGui::Button("\xef\x81\x89##first", ImVec2(kButton, kButton)))
            state.firstFrame();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("First frame");

        ImGui::SameLine(0.0f, 4.0f);

        if (ImGui::Button("\xef\x81\x88##prev", ImVec2(kButton, kButton)))
            state.previousFrame();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Previous frame");

        ImGui::SameLine(0.0f, 4.0f);

        if (ImGui::Button("\xef\x81\x91##next", ImVec2(kButton, kButton)))
            state.nextFrame();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Next frame");

        ImGui::SameLine(0.0f, 4.0f);

        if (ImGui::Button("\xef\x81\x90##last", ImVec2(kButton, kButton)))
            state.lastFrame();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Last frame");

        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);

        // Frame counter, vertically centred on the buttons
        ImGui::SameLine(0.0f, 14.0f);
        ImGui::SetCursorPosY(rowY + (kButton - ImGui::GetTextLineHeight()) * 0.5f);
        ImGui::TextColored(accent(), "%zu", state.currentFrame);
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::TextDisabled("/ %d", lastFrame);

        ImGui::SetCursorPosY(rowY + kButton + 10.0f);

        // ---- Timeline slider ----
        int selectedFrame = static_cast<int>(state.currentFrame);

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 5.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 14.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 7.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, textColor(0.06f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, textColor(0.09f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, textColor(0.12f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, accent());
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, tint(accent(), 0.15f));

        ImGui::SetNextItemWidth(-kPad);
        if (ImGui::SliderInt("##SimulationTimeline", &selectedFrame, 0, lastFrame, "Frame %d")) {
            state.currentFrame = static_cast<std::size_t>(selectedFrame);
        }

        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(4);

        const auto &selected = result.trace[state.currentFrame];

        ImGui::Dummy(ImVec2(0.0f, 12.0f));

        // ---- Variable inspector ----
        sectionLabel("VARIABLE INSPECTOR");

        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(12.0f, 8.0f));
        ImGui::PushStyleColor(ImGuiCol_TableHeaderBg,
                              tint(ImGui::GetStyleColorVec4(ImGuiCol_WindowBg), 0.05f));
        ImGui::PushStyleColor(ImGuiCol_TableRowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, textColor(0.03f));
        ImGui::PushStyleColor(ImGuiCol_TableBorderLight, hairline());
        ImGui::PushStyleColor(ImGuiCol_TableBorderStrong, textColor(0.18f));

        if (ImGui::BeginTable("VariableInspector",
                              4,
                              ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH
                              | ImGuiTableFlags_BordersOuterH | ImGuiTableFlags_Resizable
                              | ImGuiTableFlags_SizingStretchProp,
                              ImVec2(-kPad, 0.0f))) {
            ImGui::TableSetupColumn("Variable", ImGuiTableColumnFlags_WidthStretch, 1.4f);
            ImGui::TableSetupColumn("Previous", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Current", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch, 1.0f);

            ImGui::TableHeadersRow();

            for (const auto &variable: result.variables) {
                auto current = selected.state.values.find(variable.name);

                if (current == selected.state.values.end())
                    continue;

                const bool changed = std::find(selected.changedVariables.begin(),
                                               selected.changedVariables.end(),
                                               variable.name)
                                     != selected.changedVariables.end();

                std::string previousValue = "\xe2\x80\x94"; // em dash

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
                ImGui::TextDisabled("%s", previousValue.c_str());

                ImGui::TableSetColumnIndex(2);

                if (changed) {
                    ImGui::TextColored(accent(), "%s", currentValue.c_str());
                } else {
                    ImGui::TextUnformatted(currentValue.c_str());
                }

                ImGui::TableSetColumnIndex(3);

                // Status: a dot plus a quiet label
                {
                    const ImVec2 pos = ImGui::GetCursorScreenPos();
                    ImGui::GetWindowDrawList()
                            ->AddCircleFilled(ImVec2(pos.x + 4.0f,
                                                     pos.y + ImGui::GetTextLineHeight() * 0.5f),
                                              3.5f,
                                              u32(changed ? positive() : textColor(0.25f)),
                                              12);
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 16.0f);
                }

                if (changed) {
                    ImGui::TextColored(positive(), "CHANGED");
                } else {
                    ImGui::TextDisabled("Unchanged");
                }
            }

            ImGui::EndTable();
        }

        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar();

        ImGui::Dummy(ImVec2(0.0f, 8.0f));

        // ---- Changed variables summary (wraps instead of running off-screen) ----
        ImGui::TextDisabled("Changed variables: %zu", selected.changedVariables.size());

        const float rightEdge = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x
                                - kPad;

        for (const auto &name: selected.changedVariables) {
            const float chipWidth = ImGui::CalcTextSize(name.c_str()).x + 18.0f;

            ImGui::SameLine(0.0f, 10.0f);

            if (ImGui::GetCursorScreenPos().x + chipWidth > rightEdge)
                ImGui::NewLine();

            const ImVec2 pos = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()
                    ->AddCircleFilled(ImVec2(pos.x + 4.0f, pos.y + ImGui::GetTextLineHeight() * 0.5f),
                                      3.0f,
                                      u32(positive()),
                                      12);
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 14.0f);

            ImGui::TextColored(positive(), "%s", name.c_str());
        }
    }

    // ----------------------------------------------------
    // OUTPUT / DEBUG CONSOLE
    // ----------------------------------------------------

    static void renderConsoleToolbar(AppState &state, GLFWwindow *window, const char *title) {
        const float rowY = ImGui::GetCursorPosY();
        const float btnHeight = ImGui::GetFrameHeight();

        if (quietButton("Clear")) {
            state.clearActivity();
        }

        ImGui::SameLine(0.0f, 6.0f);

        ImGui::BeginDisabled(state.activityLog.empty() || window == nullptr);
        if (quietButton("Copy All")) {
            glfwSetClipboardString(window, state.activityLog.c_str());
        }
        ImGui::EndDisabled();

        if (title && *title) {
            const float titleWidth = ImGui::CalcTextSize(title).x;
            const float rightEdge = ImGui::GetContentRegionMax().x - kPad - titleWidth;

            ImGui::SameLine();
            ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), rightEdge));
            ImGui::SetCursorPosY(rowY + (btnHeight - ImGui::GetTextLineHeight()) * 0.5f);
            ImGui::TextDisabled("%s", title);
        }

        ImGui::SetCursorPosY(rowY + btnHeight + 8.0f);
    }

    static void renderConsoleLog(AppState &state,
                                 GLFWwindow *window,
                                 const char *title,
                                 bool autoScroll = true) {
        static bool followOutput = autoScroll;
        static char searchQuery[256] = {};
        static std::string previousLog;

        ImGui::PushID("ConsoleLogView");

        renderConsoleToolbar(state, window, title);

        // Output controls
        ImGui::SetNextItemWidth(
            std::max(180.0f, ImGui::GetContentRegionAvail().x * 0.38f)
        );

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);

        ImGui::InputTextWithHint(
            "##OutputSearch",
            "Filter output...",
            searchQuery,
            sizeof(searchQuery)
        );

        ImGui::SameLine();

        if (quietButton("Clear Filter")) {
            searchQuery[0] = '\0';
        }

        ImGui::SameLine();

        ImGui::Checkbox("Follow Output", &followOutput);

        ImGui::PopStyleVar();

        ImGui::Dummy(ImVec2(0.0f, 6.0f));

        // Output surface
        ImVec2 boxSize = ImGui::GetContentRegionAvail();
        boxSize.x = std::max(boxSize.x - kPad, 50.0f);
        boxSize.y = std::max(boxSize.y - 10.0f, 50.0f);

        const ImVec4 panelBg =
                tint(ImGui::GetStyleColorVec4(ImGuiCol_WindowBg), 0.045f);

        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));

        ImGui::PushStyleColor(ImGuiCol_ChildBg, panelBg);
        ImGui::PushStyleColor(ImGuiCol_Border, hairline());

        ImGui::BeginChild(
            "##ConsoleScrollBox",
            boxSize,
            true,
            ImGuiWindowFlags_HorizontalScrollbar
        );

        const bool logChanged = state.activityLog != previousLog;

        std::string displayBuffer;

        const std::string_view log(state.activityLog);
        const std::string_view filter(searchQuery);

        std::size_t position = 0;

        while (position < log.size()) {
            const std::size_t newline = log.find('\n', position);

            const std::size_t end =
                    newline == std::string_view::npos ? log.size() : newline;

            const std::string_view line =
                    log.substr(position, end - position);

            if (line.find(filter) != std::string_view::npos) {
                displayBuffer.append(line.data(), line.size());
                displayBuffer.push_back('\n');
            }

            position = end + 1;
        }

        // InputTextMultiline requires writable, null-terminated storage.
        displayBuffer.push_back('\0');

        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
        ImGui::PushStyleColor(
            ImGuiCol_FrameBg,
            ImVec4(0.0f, 0.0f, 0.0f, 0.0f)
        );
        ImGui::PushStyleColor(ImGuiCol_Text, textColor(0.90f));

        ImGui::InputTextMultiline(
            "##ConsoleOutput",
            displayBuffer.data(),
            displayBuffer.size(),
            ImGui::GetContentRegionAvail(),
            ImGuiInputTextFlags_ReadOnly
        );

        if (followOutput && logChanged && filter.empty()) {
            ImGui::SetScrollHereY(1.0f);
        }

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();

        previousLog = state.activityLog;

        ImGui::EndChild();

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
        ImGui::PopID();
    }

    // ----------------------------------------------------
    // PLACEHOLDER VIEWS
    // ----------------------------------------------------

    static void placeholderBullet(const char *text) {
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(pos.x + 3.0f,
                                                           pos.y
                                                           + ImGui::GetTextLineHeight() * 0.5f),
                                                    2.0f,
                                                    u32(textColor(0.35f)),
                                                    10);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 16.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, textColor(0.62f));
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
    }

    static void renderDebugConsole() {
        sectionLabel("DEBUG CONSOLE");

        ImGui::TextUnformatted("No debug session is connected yet.");

        ImGui::Dummy(ImVec2(0.0f, 8.0f));

        placeholderBullet("Debug console will be implemented later.");
        placeholderBullet("Interactive expression evaluation will appear here.");
        placeholderBullet("Step-by-step execution breakpoints will appear here.");
    }

    static void renderProblems(AppState &state) { ProblemsPanel::render(state); }

    static void renderTerminal() {
        sectionLabel("INTEGRATED TERMINAL");
        TerminalPanel::render();
    }
};
