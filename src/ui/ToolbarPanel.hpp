#pragma once

#include "AppState.hpp"
#include "CodeFormatter.hpp"
#include "FileManager.hpp"
#include "GraphStyle.hpp"
#include "SimulationController.hpp"
#include "TextEditor.h"
#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#ifdef __APPLE__
#include <crt_externs.h>
#endif

class ToolbarPanel {
public:
    static void requestSave() { saveRequestedFlag() = true; }

    static bool saveFile(AppState &state, TextEditor &editor) {
        if (state.currentFile.empty()) {
            state.appendLog("[Error] No file selected.\n");
            return false;
        }

        const std::string contents = CodeFormatter::format(editor.GetText(), state.currentFile);

        const bool ok = FileManager::writeFile(state.currentFile, contents);
        if (!ok) {
            state.appendLog("[Error] Failed to save file.\n");
            return false;
        }

        editor.SetText(contents);
        state.workspaceFiles = FileManager::listFiles(state.workDir);
        state.appendLog("[Saved] " + state.currentFile.filename().string() + " (formatted)\n");
        return true;
    }

    static void render(AppState &state, TextEditor &editor) {
        // Recompute file strings only when the file changes, not every frame
        static std::filesystem::path cached;
        static std::string name, ext;
        if (cached.native() != state.currentFile.native()) {
            cached = state.currentFile;
            name = cached.filename().string();
            ext = cached.extension().string();
        }
        const bool hasFile = !cached.empty();
        const bool isQuartz = ext == ".qrz", isAifs = ext == ".aifs";

        static double flashUntil = 0.0;
        const auto save = [&]() {
            if (hasFile && saveFile(state, editor)) flashUntil = ImGui::GetTime() + 0.6;
        };
        if (saveRequestedFlag()) {
            saveRequestedFlag() = false;
            save();
        }

        ImGui::PushStyleColor(ImGuiCol_ChildBg, toolbarBg());
        ImGui::BeginChild("KieselToolbar", ImVec2(0.0f, kBarHeight), false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleColor();

        // One style push for the whole bar
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                            ImVec2(12.0f, (kHeight - ImGui::GetFontSize()) * 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 4.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, alpha(accent(), 0.24f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, alpha(accent(), 0.38f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));

        // Channel 0 holds group backgrounds, channel 1 the controls
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);
        ImGui::SetCursorPos(ImVec2(12.0f, (kBarHeight - kHeight) * 0.5f));

        // View and file
        ImGui::BeginGroup();
        if (button("\xef\x81\xbc##explorer", "Toggle explorer", state.showSidebar))
            state.showSidebar = !state.showSidebar;
        ImGui::SameLine();
        if (button("\xef\x80\x8a##panel", "Toggle bottom panel", state.showBottomPanel))
            state.showBottomPanel = !state.showBottomPanel;
        ImGui::SameLine();
        ImGui::BeginDisabled(!hasFile);
        if (button("\xef\x83\x87##save", hasFile ? "Save (⌘S)" : "No active file",
                   ImGui::GetTime() < flashUntil))
            save();
        ImGui::EndDisabled();
        endGroup(dl);

        if (isQuartz) {
            // Build tools
            ImGui::BeginGroup();
            if (button("\xef\x9e\x96  Compile", "Compile Quartz to AIFS")) compile(state, editor);
            ImGui::SameLine();
            if (button("\xef\x81\x9b  Debug", "Validate syntax and semantics")) debugValidate(state, editor);
            ImGui::SameLine();
            if (button("Export", "Export CFG or DPN")) ImGui::OpenPopup("ExportMenu");
            if (ImGui::BeginPopup("ExportMenu")) {
                if (ImGui::MenuItem("Export CFG")) exportCFG(state, editor);
                if (ImGui::MenuItem("Export DPN")) exportDPN(state, editor);
                ImGui::EndPopup();
            }
            endGroup(dl);

            // Steps and Run belong together
            ImGui::BeginGroup();
            if (button("\xef\x81\xa8##less", "Fewer steps")) --state.simSteps;
            ImGui::SameLine();
            ImGui::SetNextItemWidth(60.0f);
            ImGui::InputInt("##steps", &state.simSteps, 0, 0);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Simulation steps");
            ImGui::SameLine();
            if (button("\xef\x81\xa7##more", "More steps")) ++state.simSteps;
            state.simSteps = std::max(1, state.simSteps);
            ImGui::SameLine(0.0f, 8.0f);
            if (runButton("Compile and run (F5)")) SimulationController::simulate(state, editor);
            endGroup(dl);
        } else if (isAifs) {
            ImGui::BeginGroup();
            if (runButton("Run simulation (F5)")) SimulationController::simulateAifs(state, editor);
            endGroup(dl);
        } else {
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("Open a .qrz file to use the toolchain");
            ImGui::SameLine();
        }

        // Active file chip on the right, hidden if it would overlap
        if (hasFile) {
            const float width = ImGui::CalcTextSize(name.c_str()).x + 30.0f;
            const float x = ImGui::GetWindowWidth() - width - 12.0f;
            if (x > ImGui::GetCursorPosX()) {
                ImGui::SetCursorPos(ImVec2(x, (kBarHeight - kHeight) * 0.5f));
                const ImVec2 p = ImGui::GetCursorScreenPos();
                dl->AddRect(p, ImVec2(p.x + width, p.y + kHeight),
                            ImGui::GetColorU32(alpha(accent(), 0.30f)), 15.0f);
                dl->AddCircleFilled(ImVec2(p.x + 12.0f, p.y + kHeight * 0.5f), 3.0f,
                                    ImGui::GetColorU32(accent()));
                dl->AddText(ImVec2(p.x + 20.0f, p.y + (kHeight - ImGui::GetFontSize()) * 0.5f),
                            ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
                ImGui::Dummy(ImVec2(width, kHeight));
            }
        }

        dl->ChannelsMerge();
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(3);
        ImGui::EndChild();

        ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(1.0f, 1.0f, 1.0f, 0.08f));
        ImGui::Separator();
        ImGui::PopStyleColor();
    }

private:
    static bool &saveRequestedFlag() {
        static bool requested = false;
        return requested;
    }

    static constexpr float kBarHeight = 50.0f;
    static constexpr float kHeight = 30.0f;

    // Sampled from the attached dark slate swatch (#17191C)
    static ImVec4 toolbarBg() { return {0.090f, 0.098f, 0.110f, 1.0f}; }

    static ImVec4 accent() { return {0.26f, 0.59f, 0.98f, 1.0f}; }

    static ImVec4 alpha(ImVec4 c, float a) {
        c.w = a;
        return c;
    }

    static bool button(const char *label, const char *tip, bool on = false) {
        ImGui::PushStyleColor(ImGuiCol_Button, alpha(accent(), on ? 0.26f : 0.0f));
        const bool clicked = ImGui::Button(label, ImVec2(0.0f, kHeight));
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", tip);
        return clicked;
    }

    // The only solid control, so the main action stands out
    static bool runButton(const char *tip) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.45f, 0.85f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accent());
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.12f, 0.36f, 0.72f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        const bool clicked = ImGui::Button("\xef\x81\x8b  Run", ImVec2(0.0f, kHeight));
        ImGui::PopStyleColor(4);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        return clicked;
    }

    static void endGroup(ImDrawList *dl) {
        ImGui::EndGroup();
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        dl->ChannelsSetCurrent(0);
        dl->AddRectFilled(ImVec2(a.x - 3.0f, a.y - 3.0f), ImVec2(b.x + 3.0f, b.y + 3.0f),
                          ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.04f)), 10.0f);
        dl->ChannelsSetCurrent(1);
        ImGui::SameLine(0.0f, 14.0f);
    }

    static void debugValidate(AppState &state, TextEditor &editor) {
        if (state.currentFile.empty() || state.currentFile.extension() != ".qrz")
            return;

        if (!saveFile(state, editor))
            return;

        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path sourceFile = fs::absolute(state.currentFile, ec);

        if (ec) {
            state.validationExecuted = true;
            state.validationSuccessful = false;
            state.validatedFile = state.currentFile;
            state.validationOutput = "Unable to resolve source file path: " + ec.message();
        } else {
            const fs::path sourceDirectory = sourceFile.parent_path();
            const auto result = state.validator.validate(sourceFile, sourceDirectory);

            state.validationExecuted = true;
            state.validationSuccessful = result.success();
            state.validatedFile = sourceFile;
            state.validationOutput = result.output;

            state.validationChecks.clear();
            state.validationChecks.push_back({
                "Quartz validation pipeline",
                result.success()
            });
        }

        state.showSidebar = true;
        state.activeSidebar = AppState::SidebarView::Debug;
    }

    static void compile(AppState &state, TextEditor &editor) {
        saveFile(state, editor);

        auto res = state.toolchain.compileToAifs(state.currentFile, state.workDir);

        state.appendLog("\n--- Compile [exit " + std::to_string(res.exitCode) + "] ---\n"
                        + res.output);

        state.workspaceFiles = FileManager::listFiles(state.workDir);
    }

    static std::string findDotBinary() {
        namespace fs = std::filesystem;
        std::error_code ec;
        for (const char *candidate: {"/opt/homebrew/bin/dot", "/usr/local/bin/dot"}) {
            if (fs::exists(candidate, ec))
                return candidate;
        }
        return "dot";
    }

    static bool renderDotToPng(const std::filesystem::path &dotPath,
                               const std::filesystem::path &pngPath,
                               std::string &logOut) {
        namespace fs = std::filesystem;
        std::error_code ec;

        const std::string dotBin = findDotBinary();
        const std::string dotStr = dotPath.string();
        const std::string pngStr = pngPath.string();

        char arg0[] = "dot";
        char arg1[] = "-Tpng";
        char arg2[] = "-o";
        char *const argv[] = {
            arg0,
            arg1,
            const_cast<char *>(dotStr.c_str()),
            arg2,
            const_cast<char *>(pngStr.c_str()),
            nullptr
        };

#ifdef __APPLE__
        char *const *envp = *_NSGetEnviron();
#else
        extern char **environ;
        char *const *envp = environ;
#endif

        pid_t pid = -1;
        const int spawnErr = posix_spawn(&pid, dotBin.c_str(), nullptr, nullptr, argv, envp);
        if (spawnErr != 0) {
            logOut = "posix_spawn(" + dotBin + ") failed: " + std::strerror(spawnErr);
            return false;
        }

        int status = 0;
        while (waitpid(pid, &status, 0) < 0) {
            if (errno != EINTR) {
                logOut = std::string("waitpid failed: ") + std::strerror(errno);
                return false;
            }
        }

        const int exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        const bool ok = (exitCode == 0)
                        && fs::exists(pngPath, ec)
                        && (fs::file_size(pngPath, ec) > 0);

        if (!ok) {
            logOut = "dot=" + dotBin
                     + " exit=" + std::to_string(exitCode)
                     + " png=" + pngStr
                     + " exists=" + (fs::exists(pngPath, ec) ? "1" : "0");
        }
        return ok;
    }

    static void exportCFG(AppState &state, TextEditor &editor) {
        saveFile(state, editor);

        namespace fs = std::filesystem;
        if (state.currentFile.empty()) {
            state.appendLog("[CFG PNG] No active file.\n");
            return;
        }

        const fs::path stem = state.currentFile.stem();
        const fs::path outDir = state.workDir.empty() ? state.currentFile.parent_path() : state.workDir;
        const fs::path dotPath = outDir / (stem.string() + "_cfg.dot");
        const fs::path pngPath = outDir / (stem.string() + "_cfg.png");

        const std::string dot = graphstyle::build(
            stem.string() + "  ·  Execution Flow",
            state.hasSimulation() ? &state.simulation->trace : nullptr,
            "BB");

        if (!FileManager::writeFile(dotPath, dot)) {
            state.appendLog("[CFG PNG] Failed to write " + dotPath.string() + "\n");
            return;
        }

        std::string dotLog;
        if (renderDotToPng(dotPath, pngPath, dotLog)) {
            state.appendLog("[CFG PNG] Saved " + pngPath.string() + "\n");
        } else {
            state.appendLog("[CFG PNG] dot failed: " + dotLog + "\n");
        }

        state.workspaceFiles = FileManager::listFiles(state.workDir);
    }

    static void exportDPN(AppState &state, TextEditor &editor) {
        saveFile(state, editor);

        namespace fs = std::filesystem;
        if (state.currentFile.empty()) {
            state.appendLog("[DPN PNG] No active file.\n");
            return;
        }

        const fs::path stem = state.currentFile.stem();
        const fs::path outDir = state.workDir.empty() ? state.currentFile.parent_path() : state.workDir;
        const fs::path dotPath = outDir / (stem.string() + "_dpn.dot");
        const fs::path pngPath = outDir / (stem.string() + "_dpn.png");

        const std::string dot = graphstyle::build(
            stem.string() + "  ·  DPN Trace",
            state.hasSimulation() ? &state.simulation->trace : nullptr,
            "t=");

        if (!FileManager::writeFile(dotPath, dot)) {
            state.appendLog("[DPN PNG] Failed to write " + dotPath.string() + "\n");
            return;
        }

        std::string dotLog;
        if (renderDotToPng(dotPath, pngPath, dotLog)) {
            state.appendLog("[DPN PNG] Saved " + pngPath.string() + "\n");
        } else {
            state.appendLog("[DPN PNG] dot failed: " + dotLog + "\n");
        }

        state.workspaceFiles = FileManager::listFiles(state.workDir);
    }
};
