#pragma once

#include "AppState.hpp"
#include "TextEditor.h"
#include "simulator/AIFSSimulator.hpp"

#include "FileManager.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

namespace SimulationController {

namespace fs = std::filesystem;

inline void simulate(AppState &state, TextEditor &editor)
{
    state.resetSimulation();
    if (state.currentFile.empty()) {
        state.appendLog("[Kiesel] No active file.\n");
        return;
    }

    fs::path source = state.currentFile;
    if (source.is_relative())
        source = state.workDir / source;

    source = fs::absolute(source).lexically_normal();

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

    fs::path aifs = source.parent_path() / (source.stem().string() + ".aifs");

    if (!fs::exists(aifs)) {
        state.appendLog("[Kiesel] Compiled AIFS file not found.\n");
        return;
    }

    try {
        auto result = kiesel::sim::AIFSSimulator::run(aifs,
                                                      static_cast<size_t>(
                                                          std::max(1, state.simSteps)));
        state.simulation = result;
        state.currentFrame = 0;

        std::string trace = formatTrace(result);

        state.appendLog("\n--- Kiesel Native Simulation ---\n");
        state.appendLog(trace);

        fs::path logFile = source.parent_path() / (source.stem().string() + ".log");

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

} // namespace SimulationController
