#pragma once

#include "Toolchain.hpp"

#include <filesystem>
#include <string>
#include <vector>

struct AppState
{
    using Path = std::filesystem::path;

    // Workspace
    Path workDir;
    Path currentFile;
    std::vector<Path> workspaceFiles;

    // Console
    std::string consoleLog;

    // Simulation
    int simSteps = 5;

    // Averest backend
    kiesel::AverestToolchain toolchain;

    // State flags
    bool loggedNoActiveQrz = false;

    // Console helpers
    void appendLog(const std::string &msg) { consoleLog += msg; }

    void clearLog() { consoleLog.clear(); }

    // Active Quartz file notifications
    void logNoActiveQrzOnce()
    {
        if (!loggedNoActiveQrz) {
            appendLog("[Info] No active .qrz file selected.\n");
            loggedNoActiveQrz = true;
        }
    }

    void resetNoActiveQrzLog() { loggedNoActiveQrz = false; }

    // File-state helpers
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
};
