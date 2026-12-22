#pragma once

#include "AppState.hpp"
#include "CodeFormatter.hpp"
#include "FileManager.hpp"
#include "SimulationController.hpp"
#include "TextEditor.h"
#include "imgui.h"

#include <algorithm>
#include <string>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <spawn.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <crt_externs.h>
#endif

class ToolbarPanel {
public:
    // ----------------------------------------------------
    // SAVE
    // ----------------------------------------------------

    static void requestSave() { saveRequestedFlag() = true; }

    static void saveFile(AppState &state, TextEditor &editor) {
        if (state.currentFile.empty()) {
            state.appendLog("[Error] No file selected.\n");
            return;
        }

        const std::string contents = CodeFormatter::format(editor.GetText(), state.currentFile);

        const bool ok = FileManager::writeFile(state.currentFile, contents);

        if (!ok) {
            state.appendLog("[Error] Failed to save file.\n");
            return;
        }

        // Refresh editor with formatted contents
        editor.SetText(contents);

        state.workspaceFiles = FileManager::listFiles(state.workDir);

        state.appendLog("[Saved] " + state.currentFile.filename().string() + " (formatted)\n");
    }

    static void render(AppState &state, TextEditor &editor) {
        const bool hasFile = !state.currentFile.empty();
        const std::string ext = hasFile ? state.currentFile.extension().string() : std::string();
        const bool isQuartz = (ext == ".qrz");
        const bool isAifs = (ext == ".aifs");

        // Toolbar surface: a hair off the window background so it reads as its own band
        ImGui::PushStyleColor(ImGuiCol_ChildBg,
                              tint(ImGui::GetStyleColorVec4(ImGuiCol_WindowBg), 0.028f));
        ImGui::BeginChild("KieselToolbar",
                          ImVec2(0.0f, kToolbarHeight),
                          false,
                          ImGuiWindowFlags_NoScrollbar);
        ImGui::PopStyleColor();

        // Vertically centre every control inside the band
        ImGui::SetCursorPos(ImVec2(kPadX, (kToolbarHeight - kControlHeight) * 0.5f));
        const float rowY = ImGui::GetCursorPosY();
        const float textY = rowY + (kControlHeight - ImGui::GetTextLineHeight()) * 0.5f;

        // ------------------------------------------------
        // LEFT: WORKSPACE CONTROLS
        // ------------------------------------------------

        iconButton("Explorer", "\xef\x81\xbc", state.showSidebar, "Toggle Explorer", [&]() {
            state.showSidebar = !state.showSidebar;
        });

        ImGui::SameLine(0.0f, kItemGap);

        iconButton("Panel", "\xef\x80\x8a", state.showBottomPanel, "Toggle Bottom Panel", [&]() {
            state.showBottomPanel = !state.showBottomPanel;
        });

        ImGui::SameLine(0.0f, kItemGap);

        separator();

        // ------------------------------------------------
        // FILE OPERATIONS
        // ------------------------------------------------

        static double saveFlashUntil = 0.0;

        if (saveRequestedFlag()) {
            saveRequestedFlag() = false;
            if (hasFile) {
                saveFile(state, editor);
                saveFlashUntil = ImGui::GetTime() + 0.14;
            }
        }

        const bool saveVisualActive = ImGui::GetTime() < saveFlashUntil;

        iconButton(
            "Save",
            "\xef\x83\x87",
            saveVisualActive,
            hasFile ? "Save File (⌘S)" : "No Active File",
            [&]() {
                if (hasFile) {
                    saveFile(state, editor);
                    saveFlashUntil = ImGui::GetTime() + 0.14;
                }
            },
            !hasFile);
        ImGui::SameLine(0.0f, kItemGap);

        separator();

        // ------------------------------------------------
        // QUARTZ TOOLCHAIN
        // ------------------------------------------------

        if (isQuartz) {
            // Secondary action: quiet tinted button with a soft outline
            actionButton("Compile",
                         "\xef\x9e\x96",
                         ImVec4(0.38f, 0.52f, 0.72f, 0.14f),
                         ImVec4(0.38f, 0.52f, 0.72f, 0.28f),
                         "Compile Quartz to AIFS",
                         [&]() { compile(state, editor); });

            ImGui::SameLine(0.0f, kItemGap);

            const float padY = std::max(0.0f, (kControlHeight - ImGui::GetTextLineHeight()) * 0.5f);
            constexpr ImVec4 fieldBg(1.0f, 1.0f, 1.0f, 0.04f);
            constexpr ImVec4 fieldHover(1.0f, 1.0f, 1.0f, 0.07f);
            constexpr ImVec4 fieldActive(1.0f, 1.0f, 1.0f, 0.10f);
            constexpr ImVec4 fieldBorder(1.0f, 1.0f, 1.0f, 0.10f);

            // Decrement steps
            ImGui::PushID("StepsMinus");
            ImGui::PushStyleColor(ImGuiCol_Button, fieldBg);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, fieldHover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, fieldActive);
            ImGui::PushStyleColor(ImGuiCol_Border, fieldBorder);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, kRounding);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));

            if (ImGui::Button("\xef\x81\xa8", ImVec2(kControlHeight, kControlHeight))) {
                state.simSteps = std::max(1, state.simSteps - 1);
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Decrease simulation steps");

            ImGui::PopStyleVar(3);
            ImGui::PopStyleColor(4);
            ImGui::PopID();

            ImGui::SameLine(0.0f, 3.0f);

            // Numeric step count field
            ImGui::SetNextItemWidth(68.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, padY));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, kRounding);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_FrameBg, fieldBg);
            ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, fieldHover);
            ImGui::PushStyleColor(ImGuiCol_FrameBgActive, fieldActive);
            ImGui::PushStyleColor(ImGuiCol_Border, fieldBorder);

            ImGui::InputInt("##SimulationSteps", &state.simSteps, 0, 0);

            ImGui::PopStyleColor(4);
            ImGui::PopStyleVar(3);

            if (state.simSteps < 1)
                state.simSteps = 1;

            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Number of simulation steps");

            ImGui::SameLine(0.0f, 3.0f);

            // Increment steps
            ImGui::PushID("StepsPlus");
            ImGui::PushStyleColor(ImGuiCol_Button, fieldBg);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, fieldHover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, fieldActive);
            ImGui::PushStyleColor(ImGuiCol_Border, fieldBorder);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, kRounding);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));

            if (ImGui::Button("\xef\x81\xa7", ImVec2(kControlHeight, kControlHeight))) {
                state.simSteps += 1;
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Increase simulation steps");

            ImGui::PopStyleVar(3);
            ImGui::PopStyleColor(4);
            ImGui::PopID();

            ImGui::SameLine(0.0f, kItemGap);

            // Primary action: solid, muted sage green
            actionButton("Run",
                         "\xef\x81\x8b",
                         ImVec4(0.18f, 0.44f, 0.32f, 1.0f),
                         ImVec4(0.22f, 0.52f, 0.38f, 1.0f),
                         "Compile and Run Simulation (F5)",
                         [&]() { SimulationController::simulate(state, editor); });

            ImGui::SameLine(0.0f, kItemGap);

            if (ImGui::Button("Export", ImVec2(0.0f, kControlHeight))) {
                ImGui::OpenPopup("QuartzExportMenu");
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Export CFG or DPN");

            if (ImGui::BeginPopup("QuartzExportMenu")) {
                if (ImGui::MenuItem("Export CFG"))
                    exportCFG(state, editor);
                if (ImGui::MenuItem("Export DPN"))
                    exportDPN(state, editor);
                ImGui::EndPopup();
            }
        } else if (isAifs) {
            actionButton("Run",
                         "\xef\x81\x8b",
                         ImVec4(0.18f, 0.44f, 0.32f, 1.0f),
                         ImVec4(0.22f, 0.52f, 0.38f, 1.0f),
                         "Run Simulation (F5)",
                         [&]() { SimulationController::simulateAifs(state, editor); });
        } else {
            ImGui::SameLine(0.0f, kItemGap);
            ImGui::SetCursorPosY(textY);
            ImGui::TextDisabled(hasFile
                                    ? "Open a .qrz file to enable toolchain"
                                    : "Open a Quartz file to begin");
        }

        // ------------------------------------------------
        // RIGHT: ACTIVE FILE
        // ------------------------------------------------

        const std::string fileLabel = hasFile
                                          ? state.currentFile.filename().string()
                                          : std::string("No active file");
        const char *fileIcon = "\xef\x85\x9b";
        constexpr float iconGap = 7.0f;
        const float iconWidth = hasFile ? ImGui::CalcTextSize(fileIcon).x + iconGap : 0.0f;
        const float textWidth = iconWidth + ImGui::CalcTextSize(fileLabel.c_str()).x;

        const float startX = std::max(ImGui::GetCursorPosX() + kItemGap,
                                      ImGui::GetWindowWidth() - textWidth - kPadX - 4.0f);

        if (hasFile) {
            ImGui::SetCursorPos(ImVec2(startX, textY));
            ImGui::TextDisabled("%s", fileIcon);

            ImGui::SameLine(0.0f, iconGap);
            ImGui::SetCursorPosY(textY);
            ImGui::PushStyleColor(ImGuiCol_Text,
                                  withAlpha(ImGui::GetStyleColorVec4(ImGuiCol_Text), 0.82f));
            ImGui::TextUnformatted(fileLabel.c_str());
            ImGui::PopStyleColor();
        } else {
            ImGui::SetCursorPos(ImVec2(startX, textY));
            ImGui::TextDisabled("No active file");
        }

        ImGui::EndChild();

        ImGui::Separator();
    }

private:
    static bool &saveRequestedFlag() {
        static bool requested = false;
        return requested;
    }

    // ----------------------------------------------------
    // LAYOUT + STYLE CONSTANTS
    // ----------------------------------------------------

    static constexpr float kToolbarHeight = 48.0f;
    static constexpr float kControlHeight = 32.0f;
    static constexpr float kPadX = 10.0f;
    static constexpr float kItemGap = 6.0f;
    static constexpr float kRounding = 6.0f;

    // One restrained accent, used only for "this panel is on" markers
    static ImVec4 accent() { return {0.26f, 0.59f, 0.98f, 1.0f}; }

    static ImVec4 withAlpha(ImVec4 c, float a) {
        c.w = a;
        return c;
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

    // ----------------------------------------------------
    // ICON BUTTON
    // ----------------------------------------------------

    template<typename Callback>
    static void iconButton(const char *id,
                           const char *icon,
                           bool active,
                           const char *tooltip,
                           Callback callback,
                           bool disabled = false) {
        ImGui::PushID(id);

        constexpr ImVec2 size(kControlHeight, kControlHeight);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const bool hovering = !disabled
                              && ImGui::IsMouseHoveringRect(pos,
                                                            ImVec2(pos.x + size.x, pos.y + size.y));

        const ImVec4 text = ImGui::GetStyleColorVec4(ImGuiCol_Text);

        // Active panels get a faint fill; everything else is invisible until hovered
        ImGui::PushStyleColor(ImGuiCol_Button,
                              active
                                  ? ImVec4(1.0f, 1.0f, 1.0f, 0.09f)
                                  : ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.08f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.0f, 1.0f, 1.0f, 0.13f));
        ImGui::PushStyleColor(ImGuiCol_Text, withAlpha(text, (active || hovering) ? 1.0f : 0.68f));

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, kRounding);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));

        if (disabled)
            ImGui::BeginDisabled();

        if (ImGui::Button(icon, size))
            callback();

        // Small accent bar under a toggled-on button
        if (active) {
            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();
            const float cx = (min.x + max.x) * 0.5f;
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(cx - 6.0f, max.y - 3.0f),
                                                      ImVec2(cx + 6.0f, max.y - 1.0f),
                                                      ImGui::GetColorU32(accent()),
                                                      1.0f);
        }

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);

        if (disabled)
            ImGui::EndDisabled();

        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(4);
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
                             Callback callback) {
        ImGui::PushID(label);

        const ImVec4 pressed(std::min(hovered.x * 1.12f, 1.0f),
                             std::min(hovered.y * 1.12f, 1.0f),
                             std::min(hovered.z * 1.12f, 1.0f),
                             std::min(hovered.w + 0.10f, 1.0f));

        ImGui::PushStyleColor(ImGuiCol_Button, normal);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hovered);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, pressed);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(hovered.x, hovered.y, hovered.z, 0.55f));

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, kRounding);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                            ImVec2(14.0f, (kControlHeight - ImGui::GetFontSize()) * 0.5f));

        const std::string text = std::string(icon) + "   " + label;

        if (ImGui::Button(text.c_str(), ImVec2(0.0f, kControlHeight)))
            callback();

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);

        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(4);

        ImGui::PopID();
    }

    // ----------------------------------------------------
    // TOOLBAR SEPARATOR
    // ----------------------------------------------------

    static void separator() {
        ImDrawList *drawList = ImGui::GetWindowDrawList();

        const ImVec2 pos = ImGui::GetCursorScreenPos();
        constexpr float height = kControlHeight;

        const float x = std::floor(pos.x + 5.0f) + 0.5f; // pixel-aligned hairline
        const float y1 = pos.y + 7.0f;
        const float y2 = pos.y + height - 7.0f;

        drawList->AddLine(ImVec2(x, y1),
                          ImVec2(x, y2),
                          ImGui::GetColorU32(
                              withAlpha(ImGui::GetStyleColorVec4(ImGuiCol_Border), 0.9f)),
                          1.0f);

        ImGui::Dummy(ImVec2(11.0f, height));
        ImGui::SameLine(0.0f, kItemGap);
    }


    // ----------------------------------------------------
    // COMPILE
    // ----------------------------------------------------

    static void compile(AppState &state, TextEditor &editor) {
        saveFile(state, editor);

        auto res = state.toolchain.compileToAifs(state.currentFile, state.workDir);

        state.appendLog("\n--- Compile [exit " + std::to_string(res.exitCode) + "] ---\n"
                        + res.output);

        state.workspaceFiles = FileManager::listFiles(state.workDir);
    }

    // ----------------------------------------------------
    // EXPORT CFG
    // ----------------------------------------------------

    static void exportCFG(AppState &state, TextEditor &editor) {
        saveFile(state, editor);

        namespace fs = std::filesystem;
        std::error_code ec;

        if (state.currentFile.empty()) {
            state.appendLog("[CFG PNG] No active file.\n");
            return;
        }

        const fs::path stem = state.currentFile.stem();
        const fs::path outDir = state.workDir.empty() ? state.currentFile.parent_path() : state.workDir;
        const fs::path dotPath = outDir / (stem.string() + "_cfg.dot");
        const fs::path pngPath = outDir / (stem.string() + "_cfg.png");

        auto escapeDotLabel = [](const std::string &raw) {
            std::string out;
            out.reserve(raw.size());
            for (char c: raw) {
                switch (c) {
                    case '\\': out += "\\\\";
                        break;
                    case '"': out += "\\\"";
                        break;
                    case '\n': out += "\\n";
                        break;
                    default: out.push_back(c);
                        break;
                }
            }
            return out;
        };

        auto sanitizeGraphId = [](const std::string &raw) {
            std::string out;
            out.reserve(raw.size());
            for (unsigned char c: raw) {
                if (std::isalnum(c) || c == '_')
                    out.push_back(static_cast<char>(c));
                else
                    out.push_back('_');
            }
            if (out.empty() || std::isdigit(static_cast<unsigned char>(out.front())))
                out.insert(out.begin(), 'g');
            return out;
        };

        std::string dot = "digraph " + sanitizeGraphId(stem.string() + "_cfg") + " {\n"
                          "  rankdir=TB;\n"
                          "  node [shape=box, style=\"rounded,filled\", fillcolor=\"#131c33\", color=\"#5c94ff\", fontcolor=\"#eef4ff\"];\n";

        if (state.hasSimulation() && !state.simulation->trace.empty()) {
            const auto &trace = state.simulation->trace;
            for (std::size_t i = 0; i < trace.size(); ++i) {
                dot += "  bb" + std::to_string(i) + " [label=\"BB" + std::to_string(i) + " (t=" + std::to_string(i) +
                        ")";
                if (!trace[i].changedVariables.empty()) {
                    dot += "\\n";
                    for (std::size_t j = 0; j < trace[i].changedVariables.size(); ++j) {
                        if (j > 0) dot += ", ";
                        dot += escapeDotLabel(trace[i].changedVariables[j]);
                    }
                }
                dot += "\"];\n";
                if (i + 1 < trace.size()) {
                    dot += "  bb" + std::to_string(i) + " -> bb" + std::to_string(i + 1) + ";\n";
                }
            }
        } else {
            const std::string src = editor.GetText();
            std::size_t lineCount = 1;
            for (char c: src) {
                if (c == '\n') ++lineCount;
            }
            dot += "  entry [label=\"entry (" + escapeDotLabel(stem.string() + ".qrz") + ")\"];\n"
                    "  body [label=\"lines: " + std::to_string(lineCount) + "\\nno simulation trace\"];\n"
                    "  exit_node [label=\"exit\", shape=oval];\n"
                    "  entry -> body;\n"
                    "  body -> exit_node;\n";
        }
        dot += "}\n";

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

    // ----------------------------------------------------
    // EXPORT DPN -> PNG
    // ----------------------------------------------------

    static std::string findDotBinary() {
        namespace fs = std::filesystem;
        std::error_code ec;
        for (const char *candidate: {"/opt/homebrew/bin/dot", "/usr/local/bin/dot"}) {
            if (fs::exists(candidate, ec))
                return candidate;
        }
        return "dot";
    }

    static std::string shellQuotePosix(const std::filesystem::path &p) {
        const std::string s = p.string();
        std::string out = "'";
        for (char c: s) {
            if (c == '\'')
                out += "'\\''";
            else
                out.push_back(c);
        }
        out.push_back('\'');
        return out;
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

    static void exportDPN(AppState &state, TextEditor &editor) {
        saveFile(state, editor);

        namespace fs = std::filesystem;
        std::error_code ec;

        if (state.currentFile.empty()) {
            state.appendLog("[DPN PNG] No active file.\n");
            return;
        }

        const fs::path stem = state.currentFile.stem();
        const fs::path outDir = state.workDir.empty() ? state.currentFile.parent_path() : state.workDir;
        const fs::path dotPath = outDir / (stem.string() + "_dpn.dot");
        const fs::path pngPath = outDir / (stem.string() + "_dpn.png");

        auto escapeDotLabel = [](const std::string &raw) {
            std::string out;
            out.reserve(raw.size());
            for (char c: raw) {
                switch (c) {
                    case '\\': out += "\\\\";
                        break;
                    case '"': out += "\\\"";
                        break;
                    case '\n': out += "\\n";
                        break;
                    default: out.push_back(c);
                        break;
                }
            }
            return out;
        };

        auto sanitizeGraphId = [](const std::string &raw) {
            std::string out;
            out.reserve(raw.size());
            for (unsigned char c: raw) {
                if (std::isalnum(c) || c == '_')
                    out.push_back(static_cast<char>(c));
                else
                    out.push_back('_');
            }
            if (out.empty() || std::isdigit(static_cast<unsigned char>(out.front())))
                out.insert(out.begin(), 'g');
            return out;
        };

        std::string dot = "digraph " + sanitizeGraphId(stem.string()) + " {\n"
                          "  rankdir=LR;\n"
                          "  node [shape=box, style=\"rounded,filled\", fillcolor=\"#131c33\", color=\"#5c94ff\", fontcolor=\"#eef4ff\"];\n";

        if (state.hasSimulation() && !state.simulation->trace.empty()) {
            const auto &trace = state.simulation->trace;
            for (std::size_t i = 0; i < trace.size(); ++i) {
                dot += "  s" + std::to_string(i) + " [label=\"t=" + std::to_string(i);
                if (!trace[i].changedVariables.empty()) {
                    dot += "\\n";
                    for (std::size_t j = 0; j < trace[i].changedVariables.size(); ++j) {
                        if (j > 0) dot += ", ";
                        dot += escapeDotLabel(trace[i].changedVariables[j]);
                    }
                }
                dot += "\"];\n";
                if (i + 1 < trace.size()) {
                    dot += "  s" + std::to_string(i) + " -> s" + std::to_string(i + 1) + ";\n";
                }
            }
        } else {
            dot += "  init [label=\"init (" + escapeDotLabel(stem.string()) + ".qrz)\"];\n"
                    "  run [label=\"no trace yet\\nrun simulation first\"];\n"
                    "  init -> run;\n";
        }
        dot += "}\n";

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
