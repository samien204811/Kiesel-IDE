#pragma once

#include "../mqrz/kdp/kdpUiController.hpp"
#include "imgui.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

class MqrzDevicePanel {
public:
    using Controller = mqrz::kdp::KdpUiController;
    using State = mqrz::kdp::SessionState;

    static Controller &sharedController() {
        return controller();
    }

    static void tick() {
        static bool initialized = false;

        if (!initialized) {
            controller().refreshPorts();
            initialized = true;
        }

        controller().tick();
    }

    static void render() {
        auto &ctl = controller();

        ImGui::PushID("MqrzDevicePanel");

        const float availWidth = ImGui::GetContentRegionAvail().x;

        renderHeader(ctl, availWidth);

        ImGui::Spacing();

        const float connectionHeight = computeConnectionHeight(ctl);
        renderConnectionCard(ctl, availWidth, connectionHeight);

        ImGui::Spacing();

        const float consoleHeight =
                std::max(180.0f, ImGui::GetContentRegionAvail().y);

        renderConsoleCard(ctl, availWidth, consoleHeight);

        ImGui::PopID();
    }

private:
    struct Palette {
        static ImVec4 cardBg() {
            return ImVec4(0.08f, 0.10f, 0.14f, 1.00f);
        }

        static ImVec4 cardBorder() {
            return ImVec4(0.18f, 0.24f, 0.33f, 1.00f);
        }

        static ImVec4 consoleBg() {
            return ImVec4(0.05f, 0.06f, 0.09f, 1.00f);
        }

        static ImVec4 consoleBorder() {
            return ImVec4(0.14f, 0.20f, 0.29f, 1.00f);
        }

        static ImVec4 accent() {
            return ImVec4(0.18f, 0.62f, 0.98f, 1.00f);
        }

        static ImVec4 errorText() {
            return ImVec4(0.98f, 0.40f, 0.44f, 1.00f);
        }
    };

    static Controller &controller() {
        static Controller instance;
        return instance;
    }

    static const char *stateName(State state) {
        switch (state) {
            case State::Disconnected: return "Disconnected";
            case State::Idle: return "Connected";
            case State::Uploading: return "Uploading";
            case State::Running: return "Running";
            case State::Stopping: return "Stopping";
        }

        return "Unknown";
    }

    static ImVec4 stateColor(State state) {
        switch (state) {
            case State::Disconnected:
                return ImVec4(0.62f, 0.66f, 0.72f, 1.00f);

            case State::Idle:
                return ImVec4(0.24f, 0.82f, 0.56f, 1.00f);

            case State::Uploading:
            case State::Stopping:
                return ImVec4(0.98f, 0.70f, 0.28f, 1.00f);

            case State::Running:
                return ImVec4(0.24f, 0.72f, 1.00f, 1.00f);
        }

        return ImVec4(0.90f, 0.92f, 0.96f, 1.00f);
    }

    template<typename Entry>
    static std::string formatEntry(const Entry &entry) {
        std::string line;

        if (entry.isError) {
            line += "[ERROR] ";
        } else if (entry.type == "PONG") {
            line += "[DEVICE] ";
        } else if (entry.type == "LOG") {
            line += "[VM] ";
        } else {
            line += "[" + entry.type + "] ";
        }

        line += entry.text;

        if (entry.pc >= 0) {
            line += " (PC " + std::to_string(entry.pc) +
                    ", line " + std::to_string(entry.line) + ")";
        }

        return line;
    }

    static void renderHeader(Controller &ctl, float width) {
        ImGui::BeginGroup();

        ImGui::TextColored(
            ImVec4(0.93f, 0.95f, 0.98f, 1.00f),
            "MQrz Device Manager"
        );

        ImGui::SameLine();
        ImGui::TextDisabled("/ Microcontroller");

        const State state = ctl.state();
        const char *label = stateName(state);
        const ImVec4 color = stateColor(state);

        const float badgeWidth =
                ImGui::CalcTextSize(label).x + 22.0f;

        if (width > badgeWidth + 240.0f) {
            ImGui::SameLine(width - badgeWidth);

            ImGui::PushStyleColor(
                ImGuiCol_ChildBg,
                ImVec4(color.x, color.y, color.z, 0.16f)
            );

            ImGui::PushStyleColor(
                ImGuiCol_Border,
                ImVec4(color.x, color.y, color.z, 0.45f)
            );

            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);

            ImGui::BeginChild(
                "##StateBadge",
                ImVec2(badgeWidth, ImGui::GetFrameHeight()),
                true,
                ImGuiWindowFlags_NoScrollbar |
                ImGuiWindowFlags_NoScrollWithMouse
            );

            const float textOffsetX =
                    (badgeWidth - ImGui::CalcTextSize(label).x) * 0.5f;

            const float textOffsetY =
            (ImGui::GetFrameHeight() -
             ImGui::GetTextLineHeight()) * 0.5f;

            ImGui::SetCursorPos(ImVec2(textOffsetX, textOffsetY));
            ImGui::TextColored(color, "%s", label);

            ImGui::EndChild();

            ImGui::PopStyleVar();
            ImGui::PopStyleColor(2);
        }

        ImGui::EndGroup();

        ImGui::Spacing();
        ImGui::Separator();

        (void) ctl;
    }

    static float computeConnectionHeight(const Controller &ctl) {
        float height = 92.0f;

        if (!ctl.activeError().empty()) {
            height += 34.0f;
        }

        if (!ctl.isConnected()) {
            height += 24.0f;
        }

        return height;
    }

    static void renderConnectionCard(
        Controller &ctl,
        float width,
        float height
    ) {
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
        ImGui::PushStyleVar(
            ImGuiStyleVar_WindowPadding,
            ImVec2(14.0f, 12.0f)
        );

        ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::cardBg());
        ImGui::PushStyleColor(ImGuiCol_Border, Palette::cardBorder());

        ImGui::BeginChild(
            "##ConnectionCard",
            ImVec2(width, height),
            true
        );

        const State state = ctl.state();
        const bool connected = ctl.isConnected();

        ImGui::TextUnformatted("Connection");
        ImGui::SameLine();

        ImGui::TextColored(
            stateColor(state),
            "· %s",
            stateName(state)
        );

        ImGui::Spacing();

        ImGui::PushStyleColor(
            ImGuiCol_FrameBg,
            Palette::consoleBg()
        );

        ImGui::PushStyleColor(
            ImGuiCol_FrameBgHovered,
            ImVec4(0.11f, 0.16f, 0.23f, 1.00f)
        );

        ImGui::PushStyleColor(
            ImGuiCol_Header,
            ImVec4(0.16f, 0.34f, 0.54f, 0.85f)
        );

        ImGui::PushStyleColor(
            ImGuiCol_HeaderHovered,
            ImVec4(0.20f, 0.44f, 0.68f, 0.90f)
        );

        ImGui::PushStyleColor(
            ImGuiCol_Button,
            ImVec4(0.13f, 0.18f, 0.25f, 1.00f)
        );

        ImGui::PushStyleColor(
            ImGuiCol_ButtonHovered,
            ImVec4(0.18f, 0.32f, 0.48f, 1.00f)
        );

        ImGui::PushStyleColor(
            ImGuiCol_ButtonActive,
            Palette::accent()
        );

        if (!connected) {
            const auto &ports = ctl.ports();
            int &selected = ctl.selectedPortIndex();

            const bool hasSelection =
                    selected >= 0 &&
                    selected < static_cast<int>(ports.size());

            const float refreshWidth = 78.0f;
            const float connectWidth = 92.0f;
            const float spacing = ImGui::GetStyle().ItemSpacing.x;

            const float comboWidth = std::max(
                100.0f,
                ImGui::GetContentRegionAvail().x -
                refreshWidth - connectWidth - spacing * 2.0f
            );

            std::string preview =
                    ports.empty()
                        ? "No serial ports found"
                        : "Select serial port";

            if (hasSelection) {
                preview = ports[static_cast<std::size_t>(selected)];
            }

            ImGui::SetNextItemWidth(comboWidth);

            if (ImGui::BeginCombo(
                "##MicrocontrollerPort",
                preview.c_str()
            )) {
                for (int i = 0; i < static_cast<int>(ports.size()); ++i) {
                    const bool isSelected = selected == i;

                    if (ImGui::Selectable(
                        ports[static_cast<std::size_t>(i)].c_str(),
                        isSelected
                    )) {
                        selected = i;
                    }

                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }

                ImGui::EndCombo();
            }

            ImGui::SameLine();

            if (ImGui::Button(
                "Refresh",
                ImVec2(refreshWidth, 0.0f)
            )) {
                ctl.refreshPorts();
            }

            ImGui::SameLine();

            ImGui::BeginDisabled(!hasSelection);

            if (ImGui::Button(
                "Connect",
                ImVec2(connectWidth, 0.0f)
            )) {
                ctl.connectSelected();
            }

            ImGui::EndDisabled();

            ImGui::Spacing();

            ImGui::TextDisabled(
                "Connect a supported microcontroller running the MQrz agent."
            );
        } else {
            if (ImGui::Button("Disconnect", ImVec2(118.0f, 0.0f))) {
                ctl.disconnect();
            }
        }

        ImGui::PopStyleColor(7);

        const std::string error = ctl.activeError();

        if (!error.empty()) {
            ImGui::Spacing();

            ImGui::TextColored(
                Palette::errorText(),
                "%s",
                error.c_str()
            );
        }

        ImGui::EndChild();

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
    }

    static void renderConsoleCard(
        Controller &ctl,
        float width,
        float height
    ) {
        static bool autoScroll = true;
        static std::size_t lastEntryCount = 0;

        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
        ImGui::PushStyleVar(
            ImGuiStyleVar_WindowPadding,
            ImVec2(14.0f, 12.0f)
        );

        ImGui::PushStyleColor(ImGuiCol_ChildBg, Palette::cardBg());
        ImGui::PushStyleColor(ImGuiCol_Border, Palette::cardBorder());

        ImGui::BeginChild(
            "##ConsoleCard",
            ImVec2(width, height),
            true
        );

        ImGui::TextUnformatted("Device Console");
        ImGui::SameLine();

        ImGui::TextDisabled(
            "(%zu)",
            ctl.console().size()
        );

        const float rightControlsWidth = 246.0f;

        if (ImGui::GetContentRegionAvail().x > rightControlsWidth) {
            ImGui::SameLine(
                ImGui::GetWindowWidth() - rightControlsWidth - 14.0f
            );
        } else {
            ImGui::SameLine();
        }

        ImGui::Checkbox("Auto-scroll", &autoScroll);
        ImGui::SameLine();

        ImGui::BeginDisabled(ctl.console().empty());

        if (ImGui::SmallButton("Copy All")) {
            std::string all;
            const auto &entries = ctl.console();

            all.reserve(entries.size() * 64);

            for (const auto &entry: entries) {
                all += formatEntry(entry);
                all += '\n';
            }

            ImGui::SetClipboardText(all.c_str());
        }

        ImGui::EndDisabled();

        ImGui::SameLine();

        if (ImGui::SmallButton("Clear")) {
            ctl.clearConsole();
            lastEntryCount = 0;
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        const float bodyHeight = std::max(
            100.0f,
            ImGui::GetContentRegionAvail().y - 22.0f
        );

        ImGui::PushStyleColor(
            ImGuiCol_ChildBg,
            Palette::consoleBg()
        );

        ImGui::PushStyleColor(
            ImGuiCol_Border,
            Palette::consoleBorder()
        );

        ImGui::PushStyleVar(
            ImGuiStyleVar_ChildRounding,
            4.0f
        );

        ImGui::PushStyleVar(
            ImGuiStyleVar_WindowPadding,
            ImVec2(10.0f, 8.0f)
        );

        ImGui::BeginChild(
            "##MQrzDeviceConsole",
            ImVec2(-1.0f, bodyHeight),
            true
        );

        const auto &entries = ctl.console();

        if (entries.empty()) {
            ImGui::TextDisabled("No device messages received.");
            lastEntryCount = 0;
        } else {
            for (std::size_t i = 0; i < entries.size(); ++i) {
                const auto &entry = entries[i];
                const std::string line = formatEntry(entry);

                ImVec4 lineColor(0.84f, 0.88f, 0.93f, 1.00f);

                if (entry.isError) {
                    lineColor = Palette::errorText();
                } else if (entry.type == "PONG") {
                    lineColor = ImVec4(0.32f, 0.84f, 0.64f, 1.00f);
                } else if (entry.type == "LOG") {
                    lineColor = ImVec4(0.45f, 0.76f, 1.00f, 1.00f);
                }

                ImGui::PushID(static_cast<int>(i));

                ImGui::PushStyleColor(ImGuiCol_Text, lineColor);

                ImGui::PushStyleColor(
                    ImGuiCol_HeaderHovered,
                    ImVec4(0.16f, 0.25f, 0.36f, 0.65f)
                );

                ImGui::PushStyleColor(
                    ImGuiCol_HeaderActive,
                    ImVec4(0.18f, 0.42f, 0.66f, 0.80f)
                );

                if (ImGui::Selectable(
                    line.c_str(),
                    false,
                    ImGuiSelectableFlags_AllowOverlap
                )) {
                    ImGui::SetClipboardText(line.c_str());
                }

                ImGui::PopStyleColor(3);
                ImGui::PopID();
            }

            if (autoScroll && entries.size() != lastEntryCount) {
                ImGui::SetScrollHereY(1.0f);
            }

            lastEntryCount = entries.size();
        }

        ImGui::EndChild();

        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);

        ImGui::TextDisabled(
            "Click any line to copy · Use Copy All for full log"
        );

        ImGui::EndChild();

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
    }
};
