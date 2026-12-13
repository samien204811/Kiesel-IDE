#pragma once

#include "Toolchain.hpp"

#include <filesystem>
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
};
