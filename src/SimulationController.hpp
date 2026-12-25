#pragma once

#include "AppState.hpp"
#include "FileManager.hpp"
#include "TextEditor.h"
#include "simulator/AIFSSimulator.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

namespace SimulationController {
    namespace fs = std::filesystem;

    namespace detail {
        inline fs::path resolveWorkspacePath(const AppState &state, const fs::path &target) {
            if (target.empty())
                return {};

            fs::path resolved = target;
            if (resolved.is_relative() && !state.workDir.empty())
                resolved = state.workDir / resolved;

            return fs::absolute(resolved).lexically_normal();
        }

        inline std::string extractTraceField(
            const std::string &trace,
            const std::string &field) {
            const std::string prefix = field + ": ";
            const std::size_t position = trace.find(prefix);

            if (position == std::string::npos)
                return {};

            const std::size_t valueStart = position + prefix.size();
            const std::size_t valueEnd = trace.find('\n', valueStart);

            return trace.substr(
                valueStart,
                valueEnd == std::string::npos
                    ? std::string::npos
                    : valueEnd - valueStart
            );
        }

        inline void runAifsFile(
            AppState &state,
            const fs::path &aifsPath,
            const fs::path &outputBase) {
            std::error_code ec;

            if (!fs::exists(aifsPath, ec)) {
                const std::string message =
                        "AIFS file not found: " + aifsPath.filename().string();

                state.appendLog("[Kiesel] " + message + "\n");
                state.appendActivity("[Error] " + message + "\n");
                return;
            }

            try {
                auto result = kiesel::sim::AIFSSimulator::run(
                    aifsPath,
                    static_cast<size_t>(std::max(1, state.simSteps))
                );

                state.simulation = result;
                state.currentFrame = 0;

                const std::string trace = formatTrace(result);

                // Preserve the complete diagnostic trace.
                state.appendLog("\n--- Kiesel Native Simulation ---\n");
                state.appendLog(trace);

                // Produce a concise user-facing summary.
                state.appendActivity("[Success] Native simulation completed\n");

                const std::string system =
                        extractTraceField(trace, "System");

                const std::string engine =
                        extractTraceField(trace, "Engine");

                const std::string frames =
                        extractTraceField(trace, "Frames");

                if (!system.empty())
                    state.appendActivity("  System: " + system + "\n");

                if (!engine.empty())
                    state.appendActivity("  Engine: " + engine + "\n");

                if (!frames.empty())
                    state.appendActivity("  Frames executed: " + frames + "\n");

                const fs::path logFile =
                        outputBase.parent_path() /
                        (outputBase.stem().string() + ".log");

                std::ofstream out(logFile, std::ios::binary);

                if (out) {
                    out << trace;
                    out.close();

                    state.appendLog(
                        "\n[Kiesel] Log saved: " +
                        logFile.filename().string() + "\n"
                    );

                    state.appendActivity(
                        "[Success] Detailed log saved: " +
                        logFile.filename().string() + "\n"
                    );
                } else {
                    state.appendLog("\n[Kiesel] Failed to write simulation log.\n");
                    state.appendActivity("[Warning] Could not save simulation log.\n");
                }
            } catch (const std::exception &e) {
                const std::string message =
                        std::string("Simulation error: ") + e.what();

                state.appendLog("[Kiesel] " + message + "\n");
                state.appendActivity("[Error] " + message + "\n");
            }

            state.workspaceFiles = FileManager::listFiles(state.workDir);
        }
    } // namespace detail

    inline void simulateAifs(AppState &state, const TextEditor &editor) {
        state.resetSimulation();
        if (state.currentFile.empty()) {
            state.appendLog("[Kiesel] No active file.\n");
            return;
        }

        const fs::path aifs = detail::resolveWorkspacePath(state, state.currentFile);
        if (aifs.extension() != ".aifs") {
            state.appendLog("[Kiesel] AIFS simulation requires an .aifs file.\n");
            return;
        }

        // Save current editor buffer if editing the active .aifs file
        if (!FileManager::writeFile(aifs, editor.GetText())) {
            state.appendLog("[Kiesel] Failed to save AIFS file.\n");
            return;
        }

        detail::runAifsFile(state, aifs, aifs);
    }

    inline void simulate(AppState &state, const TextEditor &editor) {
        state.resetSimulation();
        if (state.currentFile.empty()) {
            state.appendLog("[Kiesel] No active file.\n");
            return;
        }

        const fs::path source = detail::resolveWorkspacePath(state, state.currentFile);
        if (source.extension() != ".qrz") {
            state.appendLog("[Kiesel] Simulation requires a .qrz file.\n");
            return;
        }

        if (!FileManager::writeFile(source, editor.GetText())) {
            state.appendLog("[Kiesel] Failed to save source file.\n");
            return;
        }

        auto compiled = state.toolchain.compileToAifs(source, state.workDir);

        if (compiled.exitCode == 0) {
            state.appendActivity("[Success] Compilation successful\n");
        } else {
            state.appendActivity(
                "[Error] Compilation failed (exit code " +
                std::to_string(compiled.exitCode) + ")\n"
            );
        }

        state.appendLog("\n--- Compile [exit " + std::to_string(compiled.exitCode) + "] ---\n"
                        + compiled.output);

        if (compiled.exitCode != 0) {
            state.appendLog("\n[Kiesel] Simulation aborted: compilation failed.\n");
            return;
        }

        const fs::path aifs = source.parent_path() / (source.stem().string() + ".aifs");
        detail::runAifsFile(state, aifs, source);
    }
} // namespace SimulationController
