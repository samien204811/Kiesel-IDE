#pragma once

#include "AppState.hpp"
#include "FileManager.hpp"
#include "SimulationController.hpp"
#include "TextEditor.h"
#include "imgui.h"
#include "imgui_internal.h"

#include <string>

class ToolbarPanel
{
public:
    static void render(AppState &state, TextEditor &editor)
    {
        const bool hasFile = !state.currentFile.empty();
        const bool isQuartz = hasFile && state.currentFile.extension() == ".qrz";

        ImGui::BeginChild("KieselToolbar", ImVec2(0.0f, 48.0f), false, ImGuiWindowFlags_NoScrollbar);

        // ------------------------------------------------
        // LEFT: WORKSPACE CONTROLS
        // ------------------------------------------------

        iconButton("Explorer", "\xef\x81\xbc", state.showSidebar, "Toggle Explorer", [&]() {
            state.showSidebar = !state.showSidebar;
        });

        ImGui::SameLine();

        iconButton("Panel", "\xef\x80\x8a", state.showBottomPanel, "Toggle Bottom Panel", [&]() {
            state.showBottomPanel = !state.showBottomPanel;
        });

        ImGui::SameLine();

        separator();

        // ------------------------------------------------
        // FILE OPERATIONS
        // ------------------------------------------------

        iconButton(
            "Save",
            "\xef\x83\x87",
            false,
            hasFile ? "Save File (⌘S)" : "No Active File",
            [&]() {
                if (hasFile)
                    saveFile(state, editor);
            },
            !hasFile);

        ImGui::SameLine();

        separator();

        // ------------------------------------------------
        // QUARTZ TOOLCHAIN
        // ------------------------------------------------

        if (isQuartz) {
            actionButton("Compile",
                         "\xef\x9e\x96",
                         ImVec4(0.16f, 0.30f, 0.48f, 1.0f),
                         ImVec4(0.20f, 0.39f, 0.61f, 1.0f),
                         "Compile Quartz to AIFS",
                         [&]() { compile(state, editor); });

            ImGui::SameLine();

            ImGui::SetNextItemWidth(110.0f);

            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 7.0f));

            ImGui::InputInt("##SimulationSteps", &state.simSteps, 1, 5);

            ImGui::PopStyleVar();

            if (state.simSteps < 1)
                state.simSteps = 1;

            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Number of simulation steps");

            ImGui::SameLine();

            actionButton("Run",
                         "\xef\x81\x8b",
                         ImVec4(0.12f, 0.36f, 0.25f, 1.0f),
                         ImVec4(0.16f, 0.46f, 0.31f, 1.0f),
                         "Compile and Run Simulation (F5)",
                         [&]() { SimulationController::simulate(state, editor); });

            // ImGui::SameLine();

            // separator();

            // iconButton("CFG", "\xef\x80\x8b", false, "Export Control Flow Graph", [&]() {
            //     exportCFG(state, editor);
            // });

            // ImGui::SameLine();

            // iconButton("DPN", "\xef\x95\x82", false, "Export Data Petri Net", [&]() {
            //     exportDPN(state, editor);
            // });
        } else {
            ImGui::TextDisabled(hasFile ? "  Open a .qrz file to enable toolchain"
                                        : "  Open a Quartz file to begin");
        }

        // ------------------------------------------------
        // RIGHT: ACTIVE FILE
        // ------------------------------------------------

        const float fileWidth = 240.0f;

        ImGui::SameLine();

        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - fileWidth - 12.0f);

        if (hasFile) {
            ImGui::TextDisabled("\xef\x85\x9b  %s", state.currentFile.filename().string().c_str());
        } else {
            ImGui::TextDisabled("No active file");
        }

        ImGui::EndChild();

        ImGui::Separator();
    }

private:
    // ----------------------------------------------------
    // ICON BUTTON
    // ----------------------------------------------------

    template<typename Callback>
    static void iconButton(const char *id,
                           const char *icon,
                           bool active,
                           const char *tooltip,
                           Callback callback,
                           bool disabled = false)
    {
        ImGui::PushID(id);

        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.19f, 0.29f, 0.40f, 1.0f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        }

        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.27f, 0.34f, 1.0f));

        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.25f, 0.34f, 0.44f, 1.0f));

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 7.0f));

        if (disabled)
            ImGui::BeginDisabled();

        if (ImGui::Button(icon, ImVec2(34.0f, 34.0f)))
            callback();

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);

        if (disabled)
            ImGui::EndDisabled();

        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(3);
        ImGui::PopID();
    }

    // ----------------------------------------------------
    // COLOURED ACTION BUTTON
    // ----------------------------------------------------

    template<typename Callback>
    static void actionButton(const char *label,
                             const char *icon,
                             const ImVec4 &normal,
                             const ImVec4 &hovered,
                             const char *tooltip,
                             Callback callback)
    {
        ImGui::PushID(label);

        ImGui::PushStyleColor(ImGuiCol_Button, normal);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hovered);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.24f, 0.40f, 0.52f, 1.0f));

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 7.0f));

        const std::string text = std::string(icon) + "  " + label;

        if (ImGui::Button(text.c_str(), ImVec2(0.0f, 34.0f)))
            callback();

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);

        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(3);

        ImGui::PopID();
    }

    // ----------------------------------------------------
    // TOOLBAR SEPARATOR
    // ----------------------------------------------------

    static void separator()
    {
        ImDrawList *drawList = ImGui::GetWindowDrawList();

        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float height = ImGui::GetFrameHeight();

        const float x = pos.x + 3.0f;
        const float y1 = pos.y + 2.0f;
        const float y2 = y1 + height - 4.0f;

        drawList->AddLine(ImVec2(x, y1), ImVec2(x, y2), IM_COL32(75, 82, 94, 180), 1.0f);

        ImGui::Dummy(ImVec2(9.0f, height));
        ImGui::SameLine();
    }

    // ----------------------------------------------------
    // SAVE
    // ----------------------------------------------------

    static void saveFile(AppState &state, TextEditor &editor)
    {
        const bool ok = FileManager::writeFile(state.currentFile, editor.GetText());

        state.appendLog(ok ? "[Saved] " + state.currentFile.filename().string() + "\n"
                           : "[Error] Failed to save file.\n");

        if (ok)
            state.workspaceFiles = FileManager::listFiles(state.workDir);
    }

    // ----------------------------------------------------
    // COMPILE
    // ----------------------------------------------------

    static void compile(AppState &state, TextEditor &editor)
    {
        saveFile(state, editor);

        auto res = state.toolchain.compileToAifs(state.currentFile, state.workDir);

        state.appendLog("\n--- Compile [exit " + std::to_string(res.exitCode) + "] ---\n"
                        + res.output);

        state.workspaceFiles = FileManager::listFiles(state.workDir);
    }

    // ----------------------------------------------------
    // EXPORT CFG
    // ----------------------------------------------------

    static void exportCFG(AppState &state, TextEditor &editor)
    {
        saveFile(state, editor);

        auto res = state.toolchain.exportCfg(state.currentFile, state.workDir);

        state.appendLog("\n--- CFG [exit " + std::to_string(res.exitCode) + "] ---\n" + res.output);

        state.workspaceFiles = FileManager::listFiles(state.workDir);
    }

    // ----------------------------------------------------
    // EXPORT DPN
    // ----------------------------------------------------

    static void exportDPN(AppState &state, TextEditor &editor)
    {
        saveFile(state, editor);

        auto res = state.toolchain.exportDpn(state.currentFile, state.workDir);

        state.appendLog("\n--- DPN [exit " + std::to_string(res.exitCode) + "] ---\n" + res.output);

        state.workspaceFiles = FileManager::listFiles(state.workDir);
    }
};
