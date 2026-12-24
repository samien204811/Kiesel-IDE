#pragma once

#include "Toolchain.hpp"
#include "simulator/AIFSSimulator.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

struct ValidationDiagnostic {
    enum class Severity {
        Error,
        Warning,
        Info
    };

    Severity severity = Severity::Error;
    std::string file;
    int line = 0;
    int column = 0;
    std::string message;
};

struct ValidationCheck {
    std::string name;
    bool passed = false;
};

struct AppState {
    using Path = std::filesystem::path;

    // ========================================================
    // WORKSPACE
    // ========================================================

    Path workDir;
    Path currentFile;
    std::vector<Path> workspaceFiles;

    // ========================================================
    // CONSOLE AND TOOLCHAIN
    // ========================================================

    std::string consoleLog;
    std::string activityLog;
    int simSteps = 10;

    kiesel::AverestToolchain toolchain;
    kiesel::KieselValidatorTool validator;

    // ========================================================
    // QUARTZ VALIDATION
    // ========================================================

    bool validationExecuted = false;
    bool validationSuccessful = false;

    Path validatedFile;

    std::vector<ValidationCheck> validationChecks;
    std::vector<ValidationDiagnostic> validationDiagnostics;

    std::string validationOutput;

    // ========================================================
    // SIMULATION DEBUGGER
    // ========================================================

    std::optional<kiesel::sim::Result> simulation;
    std::size_t currentFrame = 0;

    bool loggedNoActiveQrz = false;

    // ========================================================
    // IDE SIDEBAR
    // ========================================================

    enum class SidebarView { Explorer, Search, SourceControl, Debug };

    bool showSidebar = true;
    SidebarView activeSidebar = SidebarView::Explorer;

    float sidebarWidth = 240.0f;

    // ========================================================
    // BOTTOM PANEL
    // ========================================================

    enum class BottomPanelTab { Problems, Output, DebugConsole, Terminal, Simulation };

    bool showBottomPanel = true;
    BottomPanelTab activeBottomTab = BottomPanelTab::Simulation;

    float bottomPanelHeight = 220.0f;

    // ========================================================
    // IDE LAYOUT
    // ========================================================

    enum class WorkspaceView { Editor, AIFSVisualizer };

    WorkspaceView activeWorkspaceView = WorkspaceView::Editor;

    bool showStatusBar = true;
    bool showActivityBar = true;

    bool showInspector = false;
    float inspectorWidth = 260.0f;

    // ========================================================
    // LOGGING
    // ========================================================

    void appendLog(const std::string &msg) { consoleLog += msg; }

    void clearLog() { consoleLog.clear(); }

    void logNoActiveQrzOnce() {
        if (!loggedNoActiveQrz) {
            appendLog("[Info] No active .qrz file selected.\n");
            loggedNoActiveQrz = true;
        }
    }

    void resetNoActiveQrzLog() { loggedNoActiveQrz = false; }

    void appendActivity(const std::string &msg) {
        activityLog += msg;
    }

    void clearActivity() {
        activityLog.clear();
    }

    // ========================================================
    // FILE STATE
    // ========================================================

    [[nodiscard]] bool hasActiveFile() const {
        return !currentFile.empty() && std::filesystem::exists(currentFile);
    }

    [[nodiscard]] bool hasActiveQrz() const { return hasActiveFile() && currentFile.extension() == ".qrz"; }

    [[nodiscard]] bool hasActiveAifs() const { return hasActiveFile() && currentFile.extension() == ".aifs"; }

    [[nodiscard]] bool hasWorkspace() const {
        return !workDir.empty() && std::filesystem::exists(workDir)
               && std::filesystem::is_directory(workDir);
    }

    // ========================================================
    // SIMULATION STATE
    // ========================================================

    [[nodiscard]] bool hasSimulation() const {
        return simulation.has_value() && simulation->success && !simulation->trace.empty();
    }

    void resetSimulation() {
        simulation.reset();
        currentFrame = 0;
    }

    void previousFrame() {
        if (hasSimulation() && currentFrame > 0)
            --currentFrame;
    }

    void nextFrame() {
        if (hasSimulation() && currentFrame + 1 < simulation->trace.size())
            ++currentFrame;
    }

    void firstFrame() { currentFrame = 0; }

    void lastFrame() {
        if (hasSimulation())
            currentFrame = simulation->trace.size() - 1;
    }
};
