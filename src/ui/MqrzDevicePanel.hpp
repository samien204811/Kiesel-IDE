#pragma once

#include "../mqrz/kdp/kdpUiController.hpp"
#include "imgui.h"

#include <string>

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

        ImGui::TextUnformatted("MQrz Device Manager");
        ImGui::SameLine();
        ImGui::TextDisabled("/ Microcontroller");
        ImGui::Separator();
        ImGui::Spacing();

        renderConnection(ctl);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        renderConsole(ctl);
    }

private:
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
                return ImVec4(0.65f, 0.65f, 0.68f, 1.0f);
            case State::Idle:
                return ImVec4(0.30f, 0.74f, 0.55f, 1.0f);
            case State::Uploading:
            case State::Stopping:
                return ImVec4(0.95f, 0.68f, 0.30f, 1.0f);
            case State::Running:
                return ImVec4(0.30f, 0.65f, 0.98f, 1.0f);
        }
        return ImVec4(1, 1, 1, 1);
    }

    static void renderConnection(Controller &ctl) {
        const State state = ctl.state();

        ImGui::TextUnformatted("Connection");
        ImGui::SameLine();
        ImGui::TextColored(stateColor(state), "%s", stateName(state));

        ImGui::Spacing();

        const bool connected = ctl.isConnected();

        if (!connected) {
            const auto &ports = ctl.ports();
            int &selected = ctl.selectedPortIndex();

            std::string preview = "Select serial port";
            if (selected >= 0 && selected < static_cast<int>(ports.size())) {
                preview = ports[static_cast<size_t>(selected)];
            }

            ImGui::SetNextItemWidth(310.0f);
            if (ImGui::BeginCombo("##MicrocontrollerPort", preview.c_str())) {
                for (int i = 0; i < static_cast<int>(ports.size()); ++i) {
                    const bool isSelected = selected == i;
                    if (ImGui::Selectable(ports[static_cast<size_t>(i)].c_str(), isSelected)) {
                        selected = i;
                    }
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            ImGui::SameLine();

            if (ImGui::Button("Refresh")) {
                ctl.refreshPorts();
            }

            ImGui::SameLine();

            if (ImGui::Button("Connect")) {
                ctl.connectSelected();
            }
        } else {
            if (ImGui::Button("Disconnect")) {
                ctl.disconnect();
            }
        }

        const std::string error = ctl.activeError();
        if (!error.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(
                ImVec4(0.93f, 0.38f, 0.40f, 1.0f),
                "%s", error.c_str()
            );
        }

        if (!connected) {
            ImGui::TextDisabled(
                "Connect a supported microcontroller running the MQrz agent."
            );
        }
    }

    static void renderConsole(Controller &ctl) {
        ImGui::TextUnformatted("Device Console");
        ImGui::SameLine();

        if (ImGui::SmallButton("Clear")) {
            ctl.clearConsole();
        }

        ImGui::Spacing();

        ImGui::BeginChild(
            "##MQrzDeviceConsole",
            ImVec2(0, 0),
            true,
            ImGuiWindowFlags_HorizontalScrollbar
        );

        const auto &entries = ctl.console();

        if (entries.empty()) {
            ImGui::TextDisabled("No device messages received.");
        }

        for (const auto &entry: entries) {
            if (entry.isError) {
                ImGui::TextColored(
                    ImVec4(0.93f, 0.38f, 0.40f, 1.0f),
                    "[ERROR] %s", entry.text.c_str()
                );
            } else if (entry.type == "PONG") {
                ImGui::TextColored(
                    ImVec4(0.30f, 0.74f, 0.55f, 1.0f),
                    "[DEVICE] %s", entry.text.c_str()
                );
            } else if (entry.type == "LOG") {
                ImGui::TextColored(
                    ImVec4(0.30f, 0.65f, 0.98f, 1.0f),
                    "[VM] %s", entry.text.c_str()
                );
            } else {
                ImGui::Text("[%s] %s",
                            entry.type.c_str(),
                            entry.text.c_str());
            }

            if (entry.pc >= 0) {
                ImGui::SameLine();
                ImGui::TextDisabled(
                    "(PC %d, line %d)", entry.pc, entry.line
                );
            }
        }

        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 8.0f) {
            ImGui::SetScrollHereY(1.0f);
        }

        ImGui::EndChild();
    }
};
