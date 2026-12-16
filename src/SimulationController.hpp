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

inline fs::path resolveWorkspacePath(const AppState &state, const fs::path &target)
{
    if (target.empty())
        return {};

    fs::path resolved = target;
    if (resolved.is_relative() && !state.workDir.empty())
        resolved = state.workDir / resolved;

    return fs::absolute(resolved).lexically_normal();
}

inline void runAifsFile(AppState &state, const fs::path &aifsPath, const fs::path &outputBase)
{
    std::error_code ec;
    if (!fs::exists(aifsPath, ec)) {
        state.appendLog("[Kiesel] AIFS file not found: " + aifsPath.filename().string() + "\n");
        return;
    }

    try {
        auto result = kiesel::sim::AIFSSimulator::run(aifsPath,
                                                      static_cast<size_t>(
                                                          std::max(1, state.simSteps)));
        state.simulation = result;
        state.currentFrame = 0;

        const std::string trace = formatTrace(result);

        state.appendLog("\n--- Kiesel Native Simulation ---\n");
        state.appendLog(trace);

        const fs::path logFile = outputBase.parent_path() / (outputBase.stem().string() + ".log");
        std::ofstream out(logFile, std::ios::binary);
        if (out) {
            out << trace;
            state.appendLog("\n[Kiesel] Log saved: " + logFile.filename().string() + "\n");
        } else {
            state.appendLog("\n[Kiesel] Failed to write simulation log.\n");
        }
    } catch (const std::exception &e) {
        state.appendLog(std::string("[Kiesel] Simulation error: ") + e.what() + "\n");
    }

    state.workspaceFiles = FileManager::listFiles(state.workDir);
}

} // namespace detail

inline void simulateAifs(AppState &state, TextEditor &editor)
{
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

inline void simulate(AppState &state, TextEditor &editor)
{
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