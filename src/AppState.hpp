#pragma once

#include "Toolchain.hpp"
#include "simulator/AIFSSimulator.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

struct AppState
{
    using Path = std::filesystem::path;

    Path workDir;
    Path currentFile;
    std::vector<Path> workspaceFiles;
    std::string consoleLog;
    int simSteps = 10;

    kiesel::AverestToolchain toolchain;

    // Persistent native simulation debugger state.
    std::optional<kiesel::sim::Result> simulation;
    std::size_t currentFrame = 0;

    bool loggedNoActiveQrz = false;

    void appendLog(const std::string &msg) { consoleLog += msg; }

    void clearLog() { consoleLog.clear(); }

    void logNoActiveQrzOnce()
    {
        if (!loggedNoActiveQrz) {
            appendLog("[Info] No active .qrz file selected.\n");
            loggedNoActiveQrz = true;
        }
    }

    void resetNoActiveQrzLog() { loggedNoActiveQrz = false; }

    bool hasActiveFile() const
    {
        return !currentFile.empty() && std::filesystem::exists(currentFile);
    }

    bool hasActiveQrz() const { return hasActiveFile() && currentFile.extension() == ".qrz"; }

    bool hasWorkspace() const
    {
        return !workDir.empty() && std::filesystem::exists(workDir)
               && std::filesystem::is_directory(workDir);
    }

    bool hasSimulation() const
    {
        return simulation.has_value() && simulation->success && !simulation->trace.empty();
    }

    void resetSimulation()
    {
        simulation.reset();
        currentFrame = 0;
    }

    void previousFrame()
    {
        if (hasSimulation() && currentFrame > 0)
            --currentFrame;
    }

    void nextFrame()
    {
        if (hasSimulation() && currentFrame + 1 < simulation->trace.size())
            ++currentFrame;
    }

    void firstFrame() { currentFrame = 0; }

    void lastFrame()
    {
        if (hasSimulation())
            currentFrame = simulation->trace.size() - 1;
    }
};
