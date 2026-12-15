#pragma once

#include "AppState.hpp"
#include "FileManager.hpp"
#include "TextEditor.h"
#include "imgui.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <string>

class WorkspacePanel
{
private:
    // Font Awesome Solid glyphs
    static const char *fileIcon(const std::filesystem::path &path)
    {
        const std::string ext = path.extension().string();

        if (ext == ".qrz" || ext == ".cpp" || ext == ".hpp" || ext == ".h")
            return "\xef\x87\x89"; // file-code

        if (ext == ".aifs")
            return "\xef\x85\x9b"; // file

        if (ext == ".log")
            return "\xef\x85\x9c"; // file-lines

        return fileDefaultIcon(); // fallback handled by regular file glyph below
    }

    static const char *folderIcon()
    {
        return "\xef\x81\xbc"; // folder-open
    }

    static const char *plusIcon()
    {
        return "\xef\x81\xa7"; // plus
    }

    static const char *trashIcon()
    {
        return "\xef\x87\xb8"; // trash
    }

    static const char *searchIcon()
    {
        return "\xef\x80\x82"; // magnifying-glass
    }

    static const char *gitIcon()
    {
        return "\xef\x84\xa6"; // FA 'code-branch' (U+F126); fallback: "\xef\x83\xa8" (sitemap, U+F0E8)
    }

    static const char *debugIcon()
    {
        return "\xef\x86\x88"; // bug
    }

    static const char *fileDefaultIcon()
    {
        return "\xef\x85\x9b"; // file
    }

    static ImVec4 fileColor(const std::filesystem::path &path)
    {
        const std::string ext = path.extension().string();

        if (ext == ".qrz")
            return ImVec4(0.35f, 0.75f, 0.95f, 1.0f);

        if (ext == ".aifs")
            return ImVec4(0.75f, 0.60f, 0.95f, 1.0f);

        if (ext == ".log")
            return ImVec4(0.65f, 0.75f, 0.65f, 1.0f);

        if (ext == ".cpp" || ext == ".hpp" || ext == ".h")
            return ImVec4(0.35f, 0.80f, 0.65f, 1.0f);

        return ImGui::GetStyleColorVec4(ImGuiCol_Text);
    }

    static bool isSelected(const AppState &state, const std::filesystem::path &path)
    {
        if (state.currentFile.empty())
            return false;

        return std::filesystem::absolute(path).lexically_normal()
               == std::filesystem::absolute(state.currentFile).lexically_normal();
    }

    static std::string lowercase(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });

        return value;
    }

    // ----------------------------------------------------
    // ICON BUTTON
    // ----------------------------------------------------

    static bool iconButton(const char *id, const char *icon, const char *tooltip)
    {
        ImGui::PushID(id);

        // Compact icon-only button
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 3.0f));

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);

        const bool clicked = ImGui::Button(icon, ImVec2(23.0f, 23.0f));

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);

        ImGui::PopStyleVar(2);
        ImGui::PopID();

        return clicked;
    }

    // ----------------------------------------------------
    // FILE OPERATIONS
    // ----------------------------------------------------

    static void openFile(AppState &state, TextEditor &editor, const std::filesystem::path &path)
    {
        if (!state.currentFile.empty() && std::filesystem::exists(state.currentFile)) {
            FileManager::writeFile(state.currentFile, editor.GetText());
        }

        state.currentFile = path;
        editor.SetText(FileManager::readFile(path));
    }

    static void renderFileRow(AppState &state,
                              TextEditor &editor,
                              const std::filesystem::path &path,
                              int index)
    {
        const std::string name = path.filename().string();
        const bool selected = isSelected(state, path);

        ImGui::PushID(index);

        // File icon
        ImGui::AlignTextToFramePadding();

        ImGui::PushStyleColor(ImGuiCol_Text, fileColor(path));
        ImGui::TextUnformatted(fileIcon(path));
        ImGui::PopStyleColor();

        ImGui::SameLine();

        // File name
        const float deleteWidth = 27.0f;
        const float available = std::max(30.0f, ImGui::GetContentRegionAvail().x - deleteWidth);

        if (ImGui::Selectable(name.c_str(), selected, 0, ImVec2(available, 25.0f))) {
            openFile(state, editor, path);
        }

        ImGui::SameLine();

        // Delete action
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.65f, 0.18f, 0.18f, 0.8f));

        if (iconButton("delete", trashIcon(), "Delete file")) {
            if (FileManager::deleteFile(path)) {
                if (selected) {
                    state.currentFile.clear();
                    editor.SetText("");
                }

                state.workspaceFiles = FileManager::listFiles(state.workDir);

                state.appendLog("[Deleted] " + name + "\n");

                ImGui::PopStyleColor(2);
                ImGui::PopID();
                return;
            }

            state.appendLog("[Error] Failed to delete " + name + "\n");
        }

        ImGui::PopStyleColor(2);
        ImGui::PopID();
    }

    // ----------------------------------------------------
    // EXPLORER
    // ----------------------------------------------------

    static void renderExplorer(AppState &state, TextEditor &editor)
    {
        static std::array<char, 64> newModuleName{};

        // Header row: icon + EXPLORER on left, "+" flush right
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled(folderIcon()); // or swap to a crisp FA folder UTF-8 string
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::TextDisabled("EXPLORER");

        const float plusWidth = ImGui::CalcTextSize(plusIcon()).x
                                + ImGui::GetStyle().FramePadding.x * 2.0f;
        const float rightX = ImGui::GetWindowContentRegionMax().x - plusWidth;
        if (rightX > ImGui::GetCursorPosX()) {
            ImGui::SameLine(rightX);
        } else {
            ImGui::SameLine();
        }

        if (iconButton("new_module", plusIcon(), "New Quartz module")) {
            newModuleName[0] = '\0';
            ImGui::OpenPopup("NewQuartzModule");
        }

        if (ImGui::BeginPopup("NewQuartzModule")) {
            ImGui::TextUnformatted("New Quartz Module");
            ImGui::Separator();

            ImGui::SetNextItemWidth(200.0f);
            if (ImGui::IsWindowAppearing()) {
                ImGui::SetKeyboardFocusHere();
            }

            const bool submitted = ImGui::InputTextWithHint("##moduleName",
                                                            "Module name...",
                                                            newModuleName.data(),
                                                            newModuleName.size(),
                                                            ImGuiInputTextFlags_EnterReturnsTrue);

            ImGui::SameLine();
            if (submitted || ImGui::Button("Create")) {
                if (newModuleName[0] != '\0') {
                    std::filesystem::path created
                        = FileManager::createNewModule(state.workDir, newModuleName.data());

                    state.currentFile = created;
                    editor.SetText(FileManager::readFile(created));
                    state.workspaceFiles = FileManager::listFiles(state.workDir);
                    state.appendLog("[Created] " + created.filename().string() + "\n");

                    newModuleName[0] = '\0';
                    ImGui::CloseCurrentPopup();
                }
            }

            ImGui::EndPopup();
        }

        ImGui::Separator();
        ImGui::Spacing();

        std::string workspaceName = state.workDir.filename().string();
        if (workspaceName.empty())
            workspaceName = "KIESEL WORKSPACE";

        if (ImGui::TreeNodeEx("workspace_root",
                              ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanFullWidth,
                              "%s  %s",
                              folderIcon(),
                              workspaceName.c_str())) {
            for (size_t i = 0; i < state.workspaceFiles.size(); ++i) {
                renderFileRow(state, editor, state.workspaceFiles[i], static_cast<int>(i));
            }

            ImGui::TreePop();
        }
    }

    // ----------------------------------------------------
    // SEARCH
    // ----------------------------------------------------

    static void renderSearch(AppState &state, TextEditor &editor)
    {
        static std::array<char, 128> searchQuery{};

        ImGui::TextUnformatted(searchIcon());
        ImGui::SameLine();
        ImGui::TextDisabled("SEARCH");

        ImGui::Separator();

        ImGui::SetNextItemWidth(-1.0f);

        ImGui::InputTextWithHint("##WorkspaceSearch",
                                 "Search files...",
                                 searchQuery.data(),
                                 searchQuery.size());

        const std::string query = lowercase(searchQuery.data());

        ImGui::Spacing();

        int matches = 0;

        for (size_t i = 0; i < state.workspaceFiles.size(); ++i) {
            const auto &path = state.workspaceFiles[i];

            const std::string name = lowercase(path.filename().string());

            if (!query.empty() && name.find(query) == std::string::npos)
                continue;

            if (!query.empty())
                ++matches;

            renderFileRow(state, editor, path, static_cast<int>(i));
        }

        if (!query.empty()) {
            ImGui::Spacing();
            ImGui::TextDisabled("%d matching file(s)", matches);
        }
    }

    // ----------------------------------------------------
    // SOURCE CONTROL
    // ----------------------------------------------------

    static void renderSourceControl()
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled(gitIcon());
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::TextDisabled("SOURCE CONTROL");

        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextDisabled("Git integration is not connected yet.");

        ImGui::Spacing();

        ImGui::TextWrapped("This view will eventually show changed files, staged changes, "
                           "branches and commit operations.");

        ImGui::Spacing();

        ImGui::BulletText("Changes");
        ImGui::BulletText("Staged Changes");
        ImGui::BulletText("Commit History");
        ImGui::BulletText("Branches");
    }

    // ----------------------------------------------------
    // DEBUG
    // ----------------------------------------------------

    static void renderDebug(AppState &state)
    {
        ImGui::TextUnformatted(debugIcon());
        ImGui::SameLine();
        ImGui::TextDisabled("RUN AND DEBUG");

        ImGui::Separator();

        ImGui::TextUnformatted("Kiesel Native Simulator");

        ImGui::Spacing();

        if (state.hasSimulation()) {
            const auto &result = *state.simulation;

            ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "Simulation available");

            ImGui::Text("Execution frames: %zu", result.trace.size());
            ImGui::Text("Variables: %zu", result.variables.size());

            ImGui::Spacing();

            if (ImGui::Button("Open Simulation Debugger")) {
                state.showBottomPanel = true;
                state.activeBottomTab = AppState::BottomPanelTab::Simulation;
            }
        } else {
            ImGui::TextDisabled("No simulation available.");

            ImGui::Spacing();

            ImGui::TextWrapped("Run a Quartz simulation using the Run button or F5 "
                               "to populate the debugger.");
        }
    }

public:
    // ----------------------------------------------------
    // MAIN SIDEBAR
    // ----------------------------------------------------

    static void render(AppState &state, TextEditor &editor, float width)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 10));

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(5, 4));

        ImGui::BeginChild("WorkspacePane", ImVec2(width, 0), false, ImGuiWindowFlags_NoScrollbar);

        switch (state.activeSidebar) {
        case AppState::SidebarView::Explorer:
            renderExplorer(state, editor);
            break;

        case AppState::SidebarView::Search:
            renderSearch(state, editor);
            break;

        case AppState::SidebarView::SourceControl:
            renderSourceControl();
            break;

        case AppState::SidebarView::Debug:
            renderDebug(state);
            break;
        }

        ImGui::EndChild();

        ImGui::PopStyleVar(2);
    }
};
