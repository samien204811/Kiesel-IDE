#pragma once
#include "AppState.hpp"
#include "FileManager.hpp"
#include "TextEditor.h"
#include "imgui.h"
#include <string>

class ToolbarPanel
{
public:
    static void render(AppState &state, TextEditor &editor)
    {
        if (state.currentFile.empty() || state.currentFile.extension() != ".qrz") {
            state.logNoActiveQrzOnce();
            return;
        }

        if (ImGui::Button("Save")) {
            bool ok = FileManager::writeFile(state.currentFile, editor.GetText());
            state.appendLog(ok ? ("[Saved] " + state.currentFile.filename().string() + "\n")
                               : "[Error] Failed to save file.\n");
            state.workspaceFiles = FileManager::listFiles(state.workDir);
        }
        ImGui::SameLine();

        if (ImGui::Button("Compile")) {
            FileManager::writeFile(state.currentFile, editor.GetText());
            auto res = state.toolchain.compileToAifs(state.currentFile, state.workDir);
            state.appendLog("\n--- Compile [exit " + std::to_string(res.exitCode) + "] ---\n"
                            + res.output);
            state.workspaceFiles = FileManager::listFiles(state.workDir);
        }
        ImGui::SameLine();

        ImGui::SetNextItemWidth(70);
        ImGui::InputInt("Steps", &state.simSteps);
        if (state.simSteps < 1)
            state.simSteps = 1;
        ImGui::SameLine();

        if (ImGui::Button("Simulate")) {
            FileManager::writeFile(state.currentFile, editor.GetText());
            auto res = state.toolchain.simulate(state.currentFile, state.simSteps, state.workDir);
            state.appendLog("\n--- Simulate [exit " + std::to_string(res.exitCode) + "] ---\n"
                            + res.output);
            state.workspaceFiles = FileManager::listFiles(state.workDir);
        }
        ImGui::SameLine();

        if (ImGui::Button("CFG")) {
            FileManager::writeFile(state.currentFile, editor.GetText());
            auto res = state.toolchain.exportCfg(state.currentFile, state.workDir);
            state.appendLog("\n--- CFG [exit " + std::to_string(res.exitCode) + "] ---\n"
                            + res.output);
            state.workspaceFiles = FileManager::listFiles(state.workDir);
        }
        ImGui::SameLine();

        if (ImGui::Button("DPN")) {
            FileManager::writeFile(state.currentFile, editor.GetText());
            auto res = state.toolchain.exportDpn(state.currentFile, state.workDir);
            state.appendLog("\n--- DPN [exit " + std::to_string(res.exitCode) + "] ---\n"
                            + res.output);
            state.workspaceFiles = FileManager::listFiles(state.workDir);
        }
    }
};