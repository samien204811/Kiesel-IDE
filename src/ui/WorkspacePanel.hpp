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

#ifdef __APPLE__
#include <crt_externs.h>
#include <spawn.h>
#include <sys/wait.h>
#include <cerrno>
#endif

class WorkspacePanel {
private:
    // ----------------------------------------------------
    // GLYPHS & FILE STYLING
    // ----------------------------------------------------

    static const char *fileIcon(const std::filesystem::path &path) {
        const std::string ext = path.extension().string();

        if (ext == ".qrz" || ext == ".cpp" || ext == ".hpp" || ext == ".h")
            return "\xef\x87\x89"; // file-code

        if (ext == ".aifs")
            return "\xef\x85\x9b"; // file

        if (ext == ".log")
            return "\xef\x85\x9c"; // file-lines

        if (ext == ".dot")
            return "\xef\x95\x82"; // project-diagram (Font Awesome Free)

        if (ext == ".png")
            return "\xef\x87\x85"; // file-image

        return "\xef\x85\x9b"; // file
    }

    static const char *folderIcon() { return "\xef\x81\xbc"; } // folder-open
    static const char *plusIcon() { return "\xef\x81\xa7"; } // plus
    static const char *trashIcon() { return "\xef\x87\xb8"; } // trash
    static const char *searchIcon() { return "\xef\x80\x82"; } // magnifying-glass
    static const char *gitIcon() { return "\xef\x84\xa6"; } // code-branch
    static const char *debugIcon() { return "\xef\x86\x88"; } // bug
    static const char *clearCacheIcon() { return "\xee\x94\x94"; } // broom (verify in your FA glyph set)

    static ImVec4 fileColor(const std::filesystem::path &path) {
        const std::string ext = path.extension().string();

        if (ext == ".qrz")
            return {0.35f, 0.75f, 0.95f, 1.0f};

        if (ext == ".aifs")
            return {0.75f, 0.60f, 0.95f, 1.0f};

        if (ext == ".log")
            return {0.65f, 0.75f, 0.65f, 1.0f};

        if (ext == ".cpp" || ext == ".hpp" || ext == ".h")
            return {0.35f, 0.80f, 0.65f, 1.0f};

        if (ext == ".dot" || ext == ".dpn")
            return {0.36f, 0.58f, 0.98f, 1.0f}; // royal-blue accent for graph artifacts

        if (ext == ".png")
            return {0.95f, 0.72f, 0.35f, 1.0f}; // warm amber so rendered PNGs stand out

        return ImGui::GetStyleColorVec4(ImGuiCol_Text);
    }

    static bool isSelected(const AppState &state, const std::filesystem::path &path) {
        if (state.currentFile.empty())
            return false;

        return std::filesystem::absolute(path).lexically_normal()
               == std::filesystem::absolute(state.currentFile).lexically_normal();
    }

    static std::string lowercase(std::string value) {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return value;
    }

    // ----------------------------------------------------
    // SHARED HEADER & SMALL BUTTONS
    // ----------------------------------------------------

    static void renderSectionHeader(const char *icon, const char *title) {
        constexpr float kHeaderHeight = 28.0f;
        const float startY = ImGui::GetCursorPosY();
        const float textY = startY + (kHeaderHeight - ImGui::GetTextLineHeight()) * 0.5f;

        ImGui::SetCursorPosY(textY);
        ImGui::TextDisabled("%s", icon);
        ImGui::SameLine(0.0f, 7.0f);
        ImGui::SetCursorPosY(textY);

        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 0.76f, 0.84f, 0.90f));
        ImGui::TextUnformatted(title);
        ImGui::PopStyleColor();

        ImGui::SetCursorPosY(startY + kHeaderHeight);
    }

    static bool iconButton(const char *id,
                           const char *icon,
                           const char *tooltip,
                           const ImVec2 &size = ImVec2(24.0f, 24.0f)) {
        ImGui::PushID(id);

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));

        const bool clicked = ImGui::Button(icon, size);

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);

        ImGui::PopStyleVar(3);
        ImGui::PopID();

        return clicked;
    }

    // ----------------------------------------------------
    // FILE OPERATIONS
    // ----------------------------------------------------

    static void openFile(AppState &state, TextEditor &editor, const std::filesystem::path &path) {
        if (!state.currentFile.empty() && std::filesystem::exists(state.currentFile)) {
            FileManager::writeFile(state.currentFile, editor.GetText());
        }

        state.currentFile = path;
        editor.SetText(FileManager::readFile(path));
    }

    // ----------------------------------------------------
    // FILE RENAME
    // ----------------------------------------------------

    struct RenameState {
        std::filesystem::path targetPath;
        std::array<char, 128> buffer{};
        bool openRequested = false;
    };

    static RenameState &renameState() {
        static RenameState state;
        return state;
    }

    static bool renameFile(AppState &state,
                           const std::filesystem::path &oldPath,
                           const std::string &newName) {
        if (newName.empty() || newName == "." || newName == "..") {
            state.appendLog("[Error] Invalid filename.\n");
            return false;
        }

        if (newName.find('/') != std::string::npos || newName.find('\\') != std::string::npos) {
            state.appendLog("[Error] Filename cannot contain path separators.\n");
            return false;
        }

        const std::filesystem::path newPath = oldPath.parent_path() / newName;
        if (newPath == oldPath)
            return true;

        std::error_code ec;
        if (std::filesystem::exists(newPath, ec)) {
            state.appendLog("[Error] Target already exists: " + newName + "\n");
            return false;
        }

        std::filesystem::rename(oldPath, newPath, ec);
        if (ec) {
            state.appendLog("[Error] Failed to rename " + oldPath.filename().string() + ": "
                            + ec.message() + "\n");
            return false;
        }

        if (isSelected(state, oldPath)) {
            state.currentFile = newPath;
        }

        state.workspaceFiles = FileManager::listFiles(state.workDir);
        state.appendLog("[Renamed] " + oldPath.filename().string() + " -> " + newName + "\n");
        return true;
    }

    static void renderRenamePopup(AppState &state) {
        auto &rs = renameState();

        if (rs.openRequested) {
            ImGui::OpenPopup("RenameFilePopup");
            rs.openRequested = false;
        }

        if (ImGui::BeginPopup("RenameFilePopup")) {
            ImGui::TextUnformatted("Rename File");
            ImGui::Separator();

            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::IsWindowAppearing()) {
                ImGui::SetKeyboardFocusHere();
            }

            const bool submitted = ImGui::InputTextWithHint("##renameFileInput",
                                                            "New filename...",
                                                            rs.buffer.data(),
                                                            rs.buffer.size(),
                                                            ImGuiInputTextFlags_EnterReturnsTrue
                                                            | ImGuiInputTextFlags_AutoSelectAll);

            ImGui::SameLine();
            if (submitted || ImGui::Button("Rename")) {
                if (renameFile(state, rs.targetPath, rs.buffer.data())) {
                    rs.targetPath.clear();
                    rs.buffer[0] = '\0';
                    ImGui::CloseCurrentPopup();
                }
            }

            ImGui::EndPopup();
        }
    }

#ifdef __APPLE__
    static void revealInFinder(AppState &state, const std::filesystem::path &path) {
        // No shell, so spaces and quotes in filenames are safe
        const std::string full = std::filesystem::absolute(path).string();
        char cmd[] = "open";
        char flag[] = "-R"; // reveal and select the file
        char *const argv[] = {cmd, flag, const_cast<char *>(full.c_str()), nullptr};

        pid_t pid = -1;
        int status = 0;
        bool ok = posix_spawn(&pid, "/usr/bin/open", nullptr, nullptr, argv, *_NSGetEnviron()) == 0;
        if (ok) {
            pid_t done;
            do {
                done = waitpid(pid, &status, 0);
            } while (done < 0 && errno == EINTR);
            ok = done == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
        }
        if (!ok)
            state.appendLog("[Error] Could not reveal " + path.filename().string() + "\n");
    }
#endif

    static void renderFileRow(AppState &state,
                              TextEditor &editor,
                              const std::filesystem::path &path,
                              int index) {
        constexpr float kRowHeight = 28.0f;
        constexpr float kIconColumn = 24.0f;
        constexpr float kButtonSize = 22.0f;
        constexpr float kRowPadX = 6.0f;

        const std::string name = path.filename().string();
        const bool selected = isSelected(state, path);

        ImGui::PushID(index);

        const float rowStartX = ImGui::GetCursorPosX();
        const float rowStartY = ImGui::GetCursorPosY();
        const float availWidth = std::max(40.0f, ImGui::GetContentRegionAvail().x);

        const ImVec2 rowMin = ImGui::GetCursorScreenPos();
        const ImVec2 rowMax = ImVec2(rowMin.x + availWidth, rowMin.y + kRowHeight);
        const bool rowHovered = ImGui::IsMouseHoveringRect(rowMin, rowMax);

        if (selected || rowHovered) {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const ImU32 bgCol = selected ? IM_COL32(56, 132, 210, 68) : IM_COL32(255, 255, 255, 14);
            dl->AddRectFilled(rowMin, rowMax, bgCol, 6.0f);
        }

        const float textY = rowStartY + (kRowHeight - ImGui::GetTextLineHeight()) * 0.5f;
        ImGui::SetCursorPos(ImVec2(rowStartX + kRowPadX, textY));
        ImGui::PushStyleColor(ImGuiCol_Text, fileColor(path));
        ImGui::TextUnformatted(fileIcon(path));
        ImGui::PopStyleColor();

        const float activeIndent = selected ? 3.0f : 0.0f;
        const float labelX = rowStartX + kIconColumn + activeIndent;
        const float labelWidth = std::max(36.0f,
                                          availWidth - kIconColumn - activeIndent - kButtonSize
                                          - kRowPadX * 2.0f);

        ImGui::SetCursorPos(ImVec2(labelX, rowStartY));
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));

        if (ImGui::Selectable(name.c_str(), selected, 0, ImVec2(labelWidth, kRowHeight))) {
            openFile(state, editor, path);
        }

        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);

        // Right-click context menu on the file item
        if (ImGui::BeginPopupContextItem("FileContextMenu")) {
            if (ImGui::MenuItem("Rename")) {
                auto &rs = renameState();
                rs.targetPath = path;
                std::fill(rs.buffer.begin(), rs.buffer.end(), '\0');
                const size_t copyLen = std::min(name.size(), rs.buffer.size() - 1);
                std::copy_n(name.data(), copyLen, rs.buffer.data());
                rs.openRequested = true;
            }
#ifdef __APPLE__
            if (ImGui::MenuItem("Reveal in Finder")) {
                revealInFinder(state, path);
            }
#endif
            ImGui::EndPopup();
        }

        // Delete action visible on hover or selection
        if (rowHovered || selected) {
            const float btnX = rowStartX + availWidth - kButtonSize - kRowPadX;
            const float btnY = rowStartY + (kRowHeight - kButtonSize) * 0.5f;
            ImGui::SetCursorPos(ImVec2(btnX, btnY));

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.72f, 0.20f, 0.22f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.55f, 0.14f, 0.16f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.96f, 0.98f, 0.95f));

            if (iconButton("delete", trashIcon(), "Delete file", ImVec2(kButtonSize, kButtonSize))) {
                if (FileManager::deleteFile(path)) {
                    if (selected) {
                        state.currentFile.clear();
                        editor.SetText("");
                    }

                    state.workspaceFiles = FileManager::listFiles(state.workDir);
                    state.appendLog("[Deleted] " + name + "\n");

                    ImGui::PopStyleColor(4);
                    ImGui::PopID();
                    return;
                }

                state.appendLog("[Error] Failed to delete " + name + "\n");
            }

            ImGui::PopStyleColor(4);
        }

        ImGui::SetCursorPos(ImVec2(rowStartX, rowStartY + kRowHeight + 2.0f));
        ImGui::Dummy(ImVec2(0.0f, 0.0f));

        ImGui::PopID();
    }

    // ----------------------------------------------------
    // EXPLORER
    // ----------------------------------------------------

    static void clearCache(AppState &state, TextEditor &editor) {
        if (state.workDir.empty())
            return;

        std::error_code ec;
        if (!std::filesystem::exists(state.workDir, ec))
            return;

        std::size_t removed = 0;
        std::size_t failed = 0;
        bool clearedActiveEditor = false;

        for (const auto &entry: std::filesystem::directory_iterator(state.workDir, ec)) {
            if (ec || !entry.is_regular_file(ec))
                continue;

            const std::filesystem::path &path = entry.path();
            const std::string ext = lowercase(path.extension().string());

            // Explicitly preserve .qrz source modules; only purge generated cache artifacts.
            if (ext == ".qrz" || (ext != ".aifs" && ext != ".log" && ext != ".dot" && ext != ".png"))
                continue;

            if (isSelected(state, path)) {
                state.currentFile.clear();
                editor.SetText("");
                clearedActiveEditor = true;
            }

            if (FileManager::deleteFile(path)) {
                ++removed;
            } else {
                ++failed;
            }
        }

        state.workspaceFiles = FileManager::listFiles(state.workDir);

        if (clearedActiveEditor && !state.workspaceFiles.empty()) {
            // Optional: keep workspace clean without forcing an open file.
        }

        state.appendLog("[Cache] Cleared " + std::to_string(removed)
                        + " cached file(s) (.aifs, .log)"
                        + (failed > 0 ? ", " + std::to_string(failed) + " failed" : "")
                        + ".\n");
    }

    static void renderExplorer(AppState &state, TextEditor &editor) {
        static std::array<char, 64> newModuleName{};

        const float headerY = ImGui::GetCursorPosY();
        renderSectionHeader(folderIcon(), "EXPLORER");

        constexpr float kBtnSize = 24.0f;
        constexpr float kGap = 4.0f;
        const float availW = ImGui::GetContentRegionAvail().x;
        const float rightEdge = ImGui::GetCursorPosX() + availW;
        const float btnY = headerY + (28.0f - kBtnSize) * 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.0f, 1.0f, 1.0f, 0.04f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.10f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.0f, 1.0f, 1.0f, 0.15f));

        // Clear cache (.aifs and .log only, keeps .qrz)
        ImGui::SetCursorPos(ImVec2(rightEdge - kBtnSize * 2.0f - kGap, btnY));
        if (iconButton("clear_cache",
                       clearCacheIcon(),
                       "Clear cache (.aifs, .log)",
                       ImVec2(kBtnSize, kBtnSize))) {
            clearCache(state, editor);
        }

        // New Quartz module
        ImGui::SetCursorPos(ImVec2(rightEdge - kBtnSize, btnY));
        if (iconButton("new_module", plusIcon(), "New Quartz module", ImVec2(kBtnSize, kBtnSize))) {
            newModuleName[0] = '\0';
            ImGui::OpenPopup("NewQuartzModule");
        }

        ImGui::PopStyleColor(3);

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

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 5.0f));
        const bool rootOpen = ImGui::TreeNodeEx("workspace_root",
                                                ImGuiTreeNodeFlags_DefaultOpen
                                                | ImGuiTreeNodeFlags_SpanFullWidth,
                                                "%s  %s",
                                                folderIcon(),
                                                workspaceName.c_str());
        ImGui::PopStyleVar();

        if (rootOpen) {
            if (state.workspaceFiles.empty()) {
                ImGui::Indent(12.0f);
                ImGui::TextDisabled("No files in workspace");
                ImGui::Unindent(12.0f);
            } else {
                for (size_t i = 0; i < state.workspaceFiles.size(); ++i) {
                    renderFileRow(state, editor, state.workspaceFiles[i], static_cast<int>(i));
                }
            }

            ImGui::TreePop();
        }
    }

    // ----------------------------------------------------
    // SEARCH
    // ----------------------------------------------------

    static void renderSearch(AppState &state, TextEditor &editor) {
        static std::array<char, 128> searchQuery{};

        renderSectionHeader(searchIcon(), "SEARCH");
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::SetNextItemWidth(-1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 6.0f));
        ImGui::InputTextWithHint("##WorkspaceSearch",
                                 "Search workspace files...",
                                 searchQuery.data(),
                                 searchQuery.size());
        ImGui::PopStyleVar(2);

        const std::string query = lowercase(searchQuery.data());

        ImGui::Spacing();

        int matches = 0;
        for (size_t i = 0; i < state.workspaceFiles.size(); ++i) {
            const auto &path = state.workspaceFiles[i];
            const std::string name = lowercase(path.filename().string());

            if (!query.empty() && name.find(query) == std::string::npos)
                continue;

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

    static void renderSourceControl() {
        renderSectionHeader(gitIcon(), "SOURCE CONTROL");
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextDisabled("Git integration is not connected yet.");
        ImGui::Spacing();
        ImGui::TextWrapped(
            "Planned panels include changed files, staged diffs, branches, and commits.");
        ImGui::Spacing();

        ImGui::BulletText("Changes");
        ImGui::BulletText("Staged Changes");
        ImGui::BulletText("Commit History");
        ImGui::BulletText("Branches");
    }

    // ----------------------------------------------------
    // DEBUG
    // ----------------------------------------------------

    // ----------------------------------------------------
    // DEBUG (QUARTZ VALIDATION)
    // ----------------------------------------------------

    static void renderDebug(AppState &state) {
        renderSectionHeader(debugIcon(), "QUARTZ VALIDATION");
        ImGui::Separator();
        ImGui::Spacing();

        if (!state.validationExecuted) {
            ImGui::TextDisabled("No validation run yet.");
            ImGui::Spacing();
            ImGui::TextWrapped(
                "Open a .qrz file and click Debug in the toolbar "
                "to validate its syntax and semantics.");
            return;
        }

        // File name
        ImGui::TextDisabled("%s", state.validatedFile.filename().string().c_str());
        ImGui::Spacing();

        // Status badge + Copy button on the same row
        const ImVec4 statusCol = state.validationSuccessful
                                     ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f)
                                     : ImVec4(0.95f, 0.35f, 0.35f, 1.0f);
        const char *statusLabel = state.validationSuccessful
                                      ? "Validation passed"
                                      : "Validation failed";

        ImGui::TextColored(statusCol, "%s", statusLabel);

        static double copiedUntil = 0.0;
        const bool showCopied = ImGui::GetTime() < copiedUntil;
        const char *copyLabel = showCopied ? "Copied" : "Copy";
        const float copyBtnW = ImGui::CalcTextSize(copyLabel).x + 18.0f;

        ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f,
                                 ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - copyBtnW));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 3.0f));
        if (ImGui::Button(copyLabel)) {
            ImGui::SetClipboardText(state.validationOutput.c_str());
            copiedUntil = ImGui::GetTime() + 1.2;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Copy full validator output");
        ImGui::PopStyleVar(2);

        ImGui::Spacing();

        // Validation checks
        for (const auto &check: state.validationChecks) {
            if (check.passed) {
                ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f),
                                   "[PASS] %s",
                                   check.name.c_str());
            } else {
                ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f),
                                   "[FAIL] %s",
                                   check.name.c_str());
            }
        }

        // Structured diagnostics (if populated)
        if (!state.validationDiagnostics.empty()) {
            ImGui::Spacing();
            for (const auto &diag: state.validationDiagnostics) {
                ImVec4 diagCol = ImVec4(0.95f, 0.35f, 0.35f, 1.0f);
                const char *tag = "ERR";
                if (diag.severity == ValidationDiagnostic::Severity::Warning) {
                    diagCol = ImVec4(0.95f, 0.75f, 0.30f, 1.0f);
                    tag = "WARN";
                } else if (diag.severity == ValidationDiagnostic::Severity::Info) {
                    diagCol = ImVec4(0.55f, 0.75f, 0.95f, 1.0f);
                    tag = "INFO";
                }

                ImGui::TextColored(diagCol, "[%s] %d:%d", tag, diag.line, diag.column);
                ImGui::SameLine();
                ImGui::TextWrapped("%s", diag.message.c_str());
            }
        }

        ImGui::Spacing();
        ImGui::TextDisabled("Output (select text to copy):");

        // Keep a persistent mutable buffer so ImGui preserves text selection across frames
        static std::string outputBuffer;
        static std::string lastSynced;
        if (lastSynced != state.validationOutput) {
            outputBuffer = state.validationOutput.empty()
                               ? std::string("(no output)")
                               : state.validationOutput;
            lastSynced = state.validationOutput;
        }

        const float remainingHeight = std::max(120.0f, ImGui::GetContentRegionAvail().y);

        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.08f, 0.09f, 0.11f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.10f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 8.0f));

        ImGui::InputTextMultiline(
            "##QuartzValidationOutput",
            outputBuffer.data(),
            outputBuffer.size() + 1,
            ImVec2(-1.0f, remainingHeight),
            ImGuiInputTextFlags_ReadOnly
        );

        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(2);
    }

public:
    // ----------------------------------------------------
    // MAIN SIDEBAR
    // ----------------------------------------------------

    static void render(AppState &state, TextEditor &editor, float width) {
        constexpr float kOuterPadX = 12.0f;
        constexpr float kOuterPadY = 10.0f;
        constexpr float kRightMargin = 4.0f;

        const float paneWidth = std::max(40.0f, width - kRightMargin);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(kOuterPadX, kOuterPadY));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 5.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 5.0f));

        ImGui::BeginChild("WorkspacePane",
                          ImVec2(paneWidth, 0.0f),
                          false,
                          ImGuiWindowFlags_NoScrollbar);

        ImGui::BeginGroup();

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

        // Must run every frame, outside the per-row PushID scope, so the
        // OpenPopup / BeginPopup IDs match.
        renderRenamePopup(state);

        ImGui::EndGroup();

        ImGui::EndChild();

        ImGui::PopStyleVar(3);
    }
};
