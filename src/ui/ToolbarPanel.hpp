#pragma once

#include "AppState.hpp"
#include "CodeFormatter.hpp"
#include "FileManager.hpp"
#include "GraphStyle.hpp"
#include "SimulationController.hpp"
#include "TextEditor.h"
#include "imgui.h"
#include "mqrz/compiler/MqrzCompiler.hpp"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <future>
#include <optional>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <system_error>
#include <thread>
#include <vector>
#include "MqrzDevicePanel.hpp"

#ifdef __APPLE__
#include <crt_externs.h>
#else
extern char **environ;
#endif

class ToolbarPanel {
public:
    static void requestSave() { runtimeState().saveRequested = true; }

    // Bumped on every successful save, so the editor can clear its unsaved marker.
    static unsigned saveCount() { return runtimeState().saves; }

    static bool saveFile(AppState &state, TextEditor &editor) {
        if (state.currentFile.empty()) {
            state.appendLog("[Error] No file selected.\n");
            return false;
        }
        // After an export the current file is an image; never write source text over it.
        if (isImageExtension(state.currentFile.extension())) {
            state.appendLog("[Error] Images can't be saved from the editor.\n");
            return false;
        }

        const std::string raw = editor.GetText();
        std::string contents = CodeFormatter::format(raw, state.currentFile);
        // Exactly one trailing newline, so blank lines don't pile up across saves.
        while (!contents.empty() && contents.back() == '\n') contents.pop_back();
        const std::string body = contents;
        contents += '\n';

        const std::filesystem::path target = resolveWorkPath(state, state.currentFile);
        if (!FileManager::writeFile(target, contents)) {
            state.appendLog("[Error] Failed to save file.\n");
            return false;
        }

        // SetText loses cursor/undo state, so only call it if formatting changed something.
        if (contents != raw && body != raw) {
            const auto cursor = editor.GetCursorPosition();
            editor.SetText(body);
            editor.SetCursorPosition(cursor);
        }

        auto &rt = runtimeState();
        ++rt.saves;
        rt.flashUntil = ImGui::GetTime() + 0.6;
        refreshWorkspace(state);
        state.appendLog("[Saved] " + state.currentFile.filename().string() + " (formatted)\n");
        return true;
    }

    static void render(AppState &state, TextEditor &editor) {
        auto &rt = runtimeState();
        pollExport(state, rt);
        syncFileCache(rt, state.currentFile);

        const bool hasFile = !rt.cachedFile.empty();
        const bool canSave = hasFile && !isImageExtension(rt.cachedExt);
        const bool isQuartz = (rt.cachedExt == ".qrz");
        const bool isMqrz = (rt.cachedExt == ".mqrz");
        const bool isAifs = (rt.cachedExt == ".aifs");

        const auto triggerSave = [&]() {
            if (canSave) saveFile(state, editor);
        };

        if (rt.saveRequested) {
            rt.saveRequested = false;
            triggerSave();
        }

        ImGui::PushStyleColor(ImGuiCol_ChildBg, kToolbarBg);
        ImGui::BeginChild("KieselToolbar", ImVec2(0.0f, kBarHeight), false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleColor();

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                            ImVec2(12.0f, (kHeight - ImGui::GetFontSize()) * 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 4.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, alpha(kAccent, 0.24f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, alpha(kAccent, 0.38f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);
        ImGui::SetCursorPos(ImVec2(12.0f, (kBarHeight - kHeight) * 0.5f));

        renderViewAndSaveGroup(state, rt, dl, canSave, triggerSave);

        if (isQuartz) {
            renderQuartzGroup(state, editor, rt, dl);
            renderSimulationGroup(state, editor, dl);
        } else if (isMqrz) {
            renderMqrzGroup(state, editor, dl);
        } else if (isAifs) {
            renderAifsGroup(state, editor, dl);
        } else {
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("Open a source file to use the toolchain");
            ImGui::SameLine();
        }

        if (hasFile) {
            renderActiveFilePill(dl, rt.cachedName);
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
    static constexpr float kBarHeight = 50.0f;
    static constexpr float kHeight = 30.0f;
    static constexpr int kMaxSteps = 1000000;
    static constexpr std::chrono::seconds kDotTimeout{60};
    static constexpr ImVec4 kToolbarBg{0.090f, 0.098f, 0.110f, 1.0f};
    static constexpr ImVec4 kAccent{0.26f, 0.59f, 0.98f, 1.0f};
#ifdef __APPLE__
    static constexpr const char *kSaveTip = "Save (⌘S)";
#else
    static constexpr const char *kSaveTip = "Save (Ctrl+S)";
#endif

    struct RenderResult {
        bool ok = false;
        std::string log;
    };

    struct ExportJob {
        std::future<RenderResult> result;
        std::filesystem::path source, png;
        std::string tag;
    };

    struct RuntimeState {
        unsigned saves = 0;
        bool saveRequested = false;
        double flashUntil = 0.0;
        std::filesystem::path cachedFile;
        std::string cachedName;
        std::string cachedExt;
        std::optional<ExportJob> exportJob;
    };

    static RuntimeState &runtimeState() {
        static RuntimeState state;
        return state;
    }

    static bool isImageExtension(const std::filesystem::path &ext) {
        return ext == ".png" || ext == ".svg";
    }

    static bool isImageExtension(const std::string &ext) {
        return ext == ".png" || ext == ".svg";
    }

    static std::filesystem::path resolveWorkPath(const AppState &state,
                                                 const std::filesystem::path &path) {
        if (path.is_relative() && !state.workDir.empty()) {
            return state.workDir / path;
        }
        return path;
    }

    static void syncFileCache(RuntimeState &rt, const std::filesystem::path &currentFile) {
        if (rt.cachedFile.native() == currentFile.native()) return;
        rt.cachedFile = currentFile;
        rt.cachedName = currentFile.filename().string();
        rt.cachedExt = currentFile.extension().string();
    }

    static void refreshWorkspace(AppState &state) {
        if (!state.workDir.empty()) {
            state.workspaceFiles = FileManager::listFiles(state.workDir);
        }
    }

    static ImVec4 alpha(ImVec4 c, float a) {
        c.w = a;
        return c;
    }

    static bool button(const char *label, const char *tip, bool on = false) {
        ImGui::PushStyleColor(ImGuiCol_Button, alpha(kAccent, on ? 0.26f : 0.0f));
        const bool clicked = ImGui::Button(label, ImVec2(0.0f, kHeight));
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", tip);
        }
        return clicked;
    }

    static bool runButton(const char *tip) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.45f, 0.85f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccent);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.12f, 0.36f, 0.72f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        const bool clicked = ImGui::Button("\xef\x81\x8b  Run", ImVec2(0.0f, kHeight));
        ImGui::PopStyleColor(4);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        return clicked;
    }

    static void endGroup(ImDrawList *dl) {
        ImGui::EndGroup();
        const ImVec2 a = ImGui::GetItemRectMin();
        const ImVec2 b = ImGui::GetItemRectMax();
        dl->ChannelsSetCurrent(0);
        dl->AddRectFilled(ImVec2(a.x - 3.0f, a.y - 3.0f), ImVec2(b.x + 3.0f, b.y + 3.0f),
                          ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.04f)), 10.0f);
        dl->ChannelsSetCurrent(1);
        ImGui::SameLine(0.0f, 14.0f);
    }

    template<typename SaveFn>
    static void renderViewAndSaveGroup(AppState &state,
                                       const RuntimeState &rt,
                                       ImDrawList *dl,
                                       bool canSave,
                                       SaveFn &&triggerSave) {
        ImGui::BeginGroup();
        if (button("\xef\x81\xbc##explorer", "Toggle explorer", state.showSidebar)) {
            state.showSidebar = !state.showSidebar;
        }
        ImGui::SameLine();
        if (button("\xef\x80\x8a##panel", "Toggle bottom panel", state.showBottomPanel)) {
            state.showBottomPanel = !state.showBottomPanel;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!canSave);
        if (button("\xef\x83\x87##save", canSave ? kSaveTip : "Nothing to save",
                   ImGui::GetTime() < rt.flashUntil)) {
            triggerSave();
        }
        ImGui::EndDisabled();
        endGroup(dl);
    }

    static void renderQuartzGroup(AppState &state,
                                  TextEditor &editor,
                                  RuntimeState &rt,
                                  ImDrawList *dl) {
        ImGui::BeginGroup();
        if (button("\xef\x9e\x96  Compile", "Compile Quartz to AIFS")) {
            compile(state, editor);
        }
        ImGui::SameLine();
        if (button("\xef\x81\x9b  Debug", "Validate syntax and semantics")) {
            debugValidate(state, editor);
        }
        ImGui::SameLine();

        const bool busy = rt.exportJob.has_value();
        constexpr std::array<char, 4> kSpinner{'|', '/', '-', '\\'};
        const char spin = kSpinner[static_cast<size_t>(ImGui::GetTime() * 8.0) % kSpinner.size()];
        std::string exportLabel = busy ? std::string("Rendering ") + spin : std::string("Export");
        exportLabel += "###export";

        ImGui::BeginDisabled(busy);
        if (button(exportLabel.c_str(), busy ? "Graphviz is working" : "Export a graph")) {
            ImGui::OpenPopup("ExportMenu");
        }
        ImGui::EndDisabled();

        if (ImGui::BeginPopup("ExportMenu")) {
            if (ImGui::MenuItem("Execution flow (CFG), PNG + SVG")) exportCFG(state, editor);
            if (ImGui::MenuItem("DPN trace, PNG + SVG")) exportDPN(state, editor);
            ImGui::EndPopup();
        }
        endGroup(dl);
    }

    static void renderMqrzGroup(AppState &state,
                                TextEditor &editor,
                                ImDrawList *dl) {
        auto &ctl = MqrzDevicePanel::sharedController();

        const auto deviceState = ctl.state();

        const bool connected = ctl.isConnected();
        const bool idle = deviceState == mqrz::kdp::SessionState::Idle;
        const bool running = deviceState == mqrz::kdp::SessionState::Running;

        ImGui::BeginGroup();

        if (button("\xef\x9e\x96  Compile",
                   "Compile MQrz to MQB bytecode")) {
            compile(state, editor);
        }

        ImGui::SameLine();

        ImGui::BeginDisabled(!connected || !idle);

        if (button("\xef\x80\x93  Deploy & Run",
                   "Compile, upload and execute on Microcontroller")) {
            deployMqrz(state, editor);
        }

        ImGui::EndDisabled();

        ImGui::SameLine();

        ImGui::BeginDisabled(!running);

        if (button("\xef\x81\x8d  Stop",
                   "Stop the running MQrz program")) {
            stopMqrz(state);
        }

        ImGui::EndDisabled();

        endGroup(dl);
    }

    static void deployMqrz(AppState &state, TextEditor &editor) {
        auto &ctl = MqrzDevicePanel::sharedController();

        if (!ctl.isConnected()) {
            state.appendLog(
                "[Error] Connect a Microcontroller before deployment.\n"
            );
            return;
        }

        if (ctl.state() != mqrz::kdp::SessionState::Idle) {
            state.appendLog(
                "[Error] Microcontroller is busy. Wait until it is idle.\n"
            );
            return;
        }

        if (!saveFile(state, editor)) {
            return;
        }

        std::vector<uint8_t> bytes;

        if (!compileMqrz(state, editor, bytes)) {
            return;
        }

        const std::string remoteName =
                state.currentFile.stem().string() + ".mqb";

        if (ctl.deployAndRun(remoteName, bytes, 300)) {
            state.appendLog(
                "[MQrz] Deployment started: " + remoteName + "\n"
            );
        } else {
            state.appendLog(
                "[Error] Deployment failed: " + ctl.activeError() + "\n"
            );
        }
    }

    static void stopMqrz(AppState &state) {
        auto &ctl = MqrzDevicePanel::sharedController();

        if (ctl.requestStop()) {
            state.appendLog("[MQrz] Stop requested.\n");
        } else {
            state.appendLog(
                "[Error] Could not stop VM: " + ctl.activeError() + "\n"
            );
        }
    }

    static void renderSimulationGroup(AppState &state, TextEditor &editor, ImDrawList *dl) {
        ImGui::BeginGroup();
        if (button("\xef\x81\xa8##less", "Fewer steps") && state.simSteps > 1) --state.simSteps;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(60.0f);
        ImGui::InputInt("##steps", &state.simSteps, 0, 0);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Simulation steps");
        ImGui::SameLine();
        if (button("\xef\x81\xa7##more", "More steps") && state.simSteps < kMaxSteps) ++state.simSteps;
        state.simSteps = std::clamp(state.simSteps, 1, kMaxSteps);
        ImGui::SameLine(0.0f, 8.0f);
        if (runButton("Compile and run (F5)")) {
            SimulationController::simulate(state, editor);
        }
        endGroup(dl);
    }

    static void renderAifsGroup(AppState &state, TextEditor &editor, ImDrawList *dl) {
        ImGui::BeginGroup();
        if (runButton("Run simulation (F5)")) {
            SimulationController::simulateAifs(state, editor);
        }
        endGroup(dl);
    }

    static void renderActiveFilePill(ImDrawList *dl, const std::string &name) {
        const float width = ImGui::CalcTextSize(name.c_str()).x + 30.0f;
        const float x = ImGui::GetWindowWidth() - width - 12.0f;
        if (x <= ImGui::GetCursorPosX()) return;

        ImGui::SetCursorPos(ImVec2(x, (kBarHeight - kHeight) * 0.5f));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        dl->AddRect(p, ImVec2(p.x + width, p.y + kHeight),
                    ImGui::GetColorU32(alpha(kAccent, 0.30f)), 15.0f);
        dl->AddCircleFilled(ImVec2(p.x + 12.0f, p.y + kHeight * 0.5f), 3.0f,
                            ImGui::GetColorU32(kAccent));
        dl->AddText(ImVec2(p.x + 20.0f, p.y + (kHeight - ImGui::GetFontSize()) * 0.5f),
                    ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
        ImGui::Dummy(ImVec2(width, kHeight));
    }

    static void debugValidate(AppState &state, TextEditor &editor) {
        if (state.currentFile.empty() || state.currentFile.extension() != ".qrz") {
            return;
        }
        if (!saveFile(state, editor)) {
            return;
        }

        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path sourceFile = fs::absolute(state.currentFile, ec);

        if (ec) {
            state.validationExecuted = true;
            state.validationSuccessful = false;
            state.validatedFile = state.currentFile;
            state.validationOutput = "Unable to resolve source file path: " + ec.message();
            state.validationChecks = {{"Quartz validation pipeline", false}};
        } else {
            const auto result = state.validator.validate(sourceFile, sourceFile.parent_path());
            state.validationExecuted = true;
            state.validationSuccessful = result.success();
            state.validatedFile = sourceFile;
            state.validationOutput = result.output;
            state.validationChecks = {{"Quartz validation pipeline", result.success()}};
        }

        state.showSidebar = true;
        state.activeSidebar = AppState::SidebarView::Debug;
    }

    static bool compileMqrz(AppState &state,
                            TextEditor &editor,
                            std::vector<uint8_t> &bytes) {
        mqrz::compiler::Compiler compiler;
        const auto result = compiler.compile(editor.GetText());

        if (!result.success) {
            state.appendLog("\n--- MQrz Compilation Failed ---\n");

            for (const auto &diagnostic: result.diagnostics) {
                state.appendLog(
                    "[Error] Line " +
                    std::to_string(diagnostic.line) +
                    ", Column " +
                    std::to_string(diagnostic.column) +
                    ": " +
                    diagnostic.message +
                    "\n"
                );
            }

            return false;
        }

        bytes = mqrz::serialize(result.program);

        if (bytes.empty()) {
            state.appendLog(
                "\n[Error] MQrz compilation produced invalid MQB bytecode.\n"
            );
            return false;
        }

        auto outputPath = state.currentFile;
        outputPath.replace_extension(".mqb");

        std::ofstream output(
            outputPath,
            std::ios::binary | std::ios::trunc
        );

        if (!output) {
            state.appendLog(
                "\n[Error] Could not create MQB output file: " +
                outputPath.string() + "\n"
            );
            return false;
        }

        output.write(
            reinterpret_cast<const char *>(bytes.data()),
            static_cast<std::streamsize>(bytes.size())
        );

        if (!output) {
            state.appendLog(
                "\n[Error] Failed while writing MQB output file.\n"
            );
            return false;
        }

        state.appendLog(
            "\n--- MQrz Compilation Successful ---\n"
            "Source: " + state.currentFile.filename().string() + "\n"
            "Output: " + outputPath.filename().string() + "\n"
            "Instructions: " +
            std::to_string(result.program.code.size()) + "\n"
            "Pins: " +
            std::to_string(result.program.pins.size()) + "\n"
            "Constants: " +
            std::to_string(result.program.consts.size()) + "\n"
            "MQB size: " +
            std::to_string(bytes.size()) + " bytes\n"
        );

        refreshWorkspace(state);
        return true;
    }

    static void compile(AppState &state, TextEditor &editor) {
        if (!saveFile(state, editor)) {
            return;
        }

        // ----------------------------------------------------
        // MQrz -> MQB
        // ----------------------------------------------------

        if (state.currentFile.extension() == ".mqrz") {
            std::vector<uint8_t> bytes;
            compileMqrz(state, editor, bytes);
            return;
        }

        // ----------------------------------------------------
        // Quartz -> AIFS (existing pipeline)
        // ----------------------------------------------------

        const auto res = state.toolchain.compileToAifs(
            state.currentFile,
            state.workDir
        );

        state.appendLog(
            "\n--- Compile [exit " +
            std::to_string(res.exitCode) +
            "] ---\n" +
            res.output
        );

        refreshWorkspace(state);
    }

    static std::string findDotBinary() {
        std::error_code ec;
        for (const char *candidate: {"/opt/homebrew/bin/dot", "/usr/local/bin/dot", "/usr/bin/dot"}) {
            if (std::filesystem::exists(candidate, ec)) {
                return candidate;
            }
        }
        return "dot"; // resolved through PATH by posix_spawnp
    }

    // Runs on a worker thread: must not touch AppState or ImGui.
    static RenderResult renderDot(const std::filesystem::path &dotPath,
                                  const std::filesystem::path &pngPath) {
        namespace fs = std::filesystem;
        std::error_code ec;

        fs::path svgPath = pngPath, tmpPng = pngPath, tmpSvg = pngPath, errPath = pngPath;
        svgPath.replace_extension(".svg");
        tmpPng += ".tmp";
        tmpSvg.replace_extension(".svg.tmp");
        errPath += ".log";

        // -G/-N/-E are defaults only: attributes set inside the .dot file take priority.
        std::vector<std::string> args = {
            findDotBinary(),
            "-Gdpi=220",
            "-Gsize=40,40",
            "-Gbgcolor=#0b0f1a:#17132b",
            "-Ggradientangle=90",
            "-Gpad=0.5",
            "-Gnodesep=0.45",
            "-Granksep=0.65",
            "-Gfontname=Helvetica",
            "-Gfontcolor=#f4f7ff",
            "-Nshape=box",
            "-Nstyle=rounded,filled",
            "-Nfillcolor=#1d3461:#2a1b4d",
            "-Ngradientangle=315",
            "-Ncolor=#5ee7ff",
            "-Npenwidth=1.8",
            "-Nmargin=0.22,0.12",
            "-Nfontname=Helvetica",
            "-Nfontcolor=#f4f7ff",
            "-Ecolor=#c084fc",
            "-Epenwidth=1.6",
            "-Earrowsize=0.8",
            "-Efontname=Helvetica",
            "-Efontcolor=#f0abfc",
            "-Tpng", "-o", tmpPng.string(),
            "-Tsvg", "-o", tmpSvg.string(),
            dotPath.string(),
        };

        std::vector<char *> argv;
        argv.reserve(args.size() + 1);
        for (std::string &s: args) argv.push_back(s.data());
        argv.push_back(nullptr);

#ifdef __APPLE__
        char *const *envp = *_NSGetEnviron();
#else
        char *const *envp = environ;
#endif

        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, errPath.c_str(),
                                         O_WRONLY | O_CREAT | O_TRUNC, 0600);
        pid_t pid = -1;
        const int spawnErr = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), envp);
        posix_spawn_file_actions_destroy(&actions);

        const auto cleanup = [&] {
            std::error_code ignored;
            fs::remove(tmpPng, ignored);
            fs::remove(tmpSvg, ignored);
            fs::remove(errPath, ignored);
        };

        if (spawnErr != 0) {
            cleanup();
            return {
                false, "Couldn't start Graphviz (is it installed?): "
                       + std::string(std::strerror(spawnErr))
            };
        }

        const auto deadline = std::chrono::steady_clock::now() + kDotTimeout;
        int status = 0;
        bool timedOut = false;
        for (;;) {
            const pid_t done = waitpid(pid, &status, WNOHANG);
            if (done == pid) break;
            if (done < 0 && errno != EINTR) {
                const std::string why = std::strerror(errno);
                cleanup();
                return {false, "waitpid failed: " + why};
            }
            if (std::chrono::steady_clock::now() > deadline) {
                kill(pid, SIGKILL);
                while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
                }
                timedOut = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }

        std::string errText;
        {
            std::ifstream in(errPath);
            std::string line;
            while (errText.size() < 2000 && std::getline(in, line)) errText += line + '\n';
        }

        const auto size = fs::file_size(tmpPng, ec);
        if (timedOut || !WIFEXITED(status) || WEXITSTATUS(status) != 0 || ec || size == 0) {
            cleanup();
            return {
                false, timedOut
                           ? "Graphviz timed out; try fewer steps."
                           : "Graphviz failed.\n" + errText
            };
        }

        // Replace the old images only once the new ones are complete.
        fs::rename(tmpPng, pngPath, ec);
        if (ec) {
            const std::string why = ec.message();
            cleanup();
            return {false, "Couldn't write the PNG: " + why};
        }
        fs::rename(tmpSvg, svgPath, ec);
        const bool svgOk = !ec;
        cleanup();
        return {true, svgOk ? "" : "PNG saved, but the SVG could not be written."};
    }

    static void pollExport(AppState &state, RuntimeState &rt) {
        auto &job = rt.exportJob;
        if (!job || job->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return;
        }
        const RenderResult res = job->result.get();
        if (res.ok) {
            state.appendLog("[" + job->tag + "] Saved " + job->png.string() + "\n");
            // Don't yank the view away if the user has moved to another file meanwhile.
            if (state.currentFile == job->source) {
                state.currentFile = job->png;
                state.activeWorkspaceView = AppState::WorkspaceView::Editor;
            }
        }
        if (!res.log.empty()) state.appendLog("[" + job->tag + "] " + res.log + "\n");
        job.reset();
        refreshWorkspace(state);
    }

    static void exportGraph(AppState &state,
                            TextEditor &editor,
                            const char *tag,
                            const char *suffix,
                            const char *titleSuffix,
                            const char *nodePrefix) {
        auto &rt = runtimeState();
        if (rt.exportJob || !saveFile(state, editor)) {
            return;
        }

        namespace fs = std::filesystem;
        const fs::path stem = state.currentFile.stem();
        const fs::path outDir = state.workDir.empty() ? state.currentFile.parent_path() : state.workDir;
        const fs::path dotPath = outDir / (stem.string() + suffix + ".dot");
        const fs::path pngPath = outDir / (stem.string() + suffix + ".png");

        const std::string dot = graphstyle::build(
            stem.string() + titleSuffix,
            state.hasSimulation() ? &state.simulation->trace : nullptr,
            nodePrefix);

        if (!FileManager::writeFile(dotPath, dot)) {
            state.appendLog(std::string("[") + tag + "] Failed to write " + dotPath.string() + "\n");
            return;
        }

        state.appendLog(std::string("[") + tag + "] Rendering...\n");
        rt.exportJob = ExportJob{
            std::async(std::launch::async, renderDot, dotPath, pngPath),
            state.currentFile, pngPath, tag
        };
    }

    static void exportCFG(AppState &state, TextEditor &editor) {
        exportGraph(state, editor, "CFG", "_cfg", "  ·  Execution Flow", "BB");
    }

    static void exportDPN(AppState &state, TextEditor &editor) {
        exportGraph(state, editor, "DPN", "_dpn", "  ·  DPN Trace", "t=");
    }
};
