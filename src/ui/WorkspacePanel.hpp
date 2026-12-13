#pragma once
#include "AppState.hpp"
#include "FileManager.hpp"
#include "TextEditor.h"
#include "imgui.h"
#include <array>
#include <string>

class WorkspacePanel
{
public:
    static void render(AppState &state, TextEditor &editor, float width)
    {
        static std::array<char, 64> newModuleName{};

        ImGui::BeginChild("WorkspacePane", ImVec2(width, 0), true);
        ImGui::TextUnformatted("Workspace");
        ImGui::Separator();

        ImGui::SetNextItemWidth(width - 95.0f);
        ImGui::InputTextWithHint("##newmod",
                                 "Module name",
                                 newModuleName.data(),
                                 newModuleName.size());
        ImGui::SameLine();
        if (ImGui::SmallButton("+ .qrz")) {
            fs::path created = FileManager::createNewModule(state.workDir, newModuleName.data());
            state.currentFile = created;
            editor.SetText(FileManager::readFile(created));
            state.workspaceFiles = FileManager::listFiles(state.workDir);
            state.appendLog("[Created] " + created.filename().string() + "\n");
            newModuleName[0] = '\0';
        }

        ImGui::Separator();

        for (size_t i = 0; i < state.workspaceFiles.size(); ++i) {
            const fs::path path = state.workspaceFiles[i];
            const std::string name = path.filename().string();
            const bool selected = (!state.currentFile.empty() && path == state.currentFile);

            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(name.c_str(),
                                  selected,
                                  0,
                                  ImVec2(ImGui::GetContentRegionAvail().x - 28.0f, 0.0f))) {
                if (!state.currentFile.empty() && fs::exists(state.currentFile)) {
                    FileManager::writeFile(state.currentFile, editor.GetText());
                }
                state.currentFile = path;
                editor.SetText(FileManager::readFile(path));
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("x")) {
                if (FileManager::deleteFile(path)) {
                    if (state.currentFile == path) {
                        state.currentFile.clear();
                        editor.SetText("");
                    }
                    state.workspaceFiles = FileManager::listFiles(state.workDir);
                    state.appendLog("[Deleted] " + name + "\n");
                    ImGui::PopID();
                    break;
                } else {
                    state.appendLog("[Error] Failed to delete " + name + "\n");
                }
            }
            ImGui::PopID();
        }

        ImGui::EndChild();
    }
};