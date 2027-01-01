#pragma once

#include "Toolchain.hpp"
#include "simulator/AIFSSimulator.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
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

    // Cached filesystem checks (call refreshFileState / refreshWorkspaceState on change)
    bool workspaceExists = false;
    bool activeFileExists = false;
    std::string activeFileExt;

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

    enum class BottomPanelTab { Problems, Output, DebugConsole, Terminal, Simulation, Microcontroller, QuartzAI };

    bool showBottomPanel = true;
    BottomPanelTab activeBottomTab = BottomPanelTab::Simulation;

    float bottomPanelHeight = 220.0f;

    // ========================================================
    // IDE LAYOUT
    // ========================================================

    enum class WorkspaceView { Editor, AIFSVisualizer, QuartzAI };

    WorkspaceView activeWorkspaceView = WorkspaceView::Editor;

    bool showStatusBar = true;
    bool showActivityBar = true;

    bool showInspector = false;
    float inspectorWidth = 260.0f;

    // ========================================================
    // LOGGING
    // ========================================================

    void appendLog(std::string_view msg) { consoleLog.append(msg); }

    void appendLogLine(std::string_view msg) {
        consoleLog.append(msg);
        consoleLog.push_back('\n');
    }

    void clearLog() { consoleLog.clear(); }

    void logNoActiveQrzOnce() {
        if (!loggedNoActiveQrz) {
            appendLog("[Info] No active .qrz file selected.\n");
            loggedNoActiveQrz = true;
        }
    }

    void resetNoActiveQrzLog() { loggedNoActiveQrz = false; }

    void appendActivity(std::string_view msg) { activityLog.append(msg); }

    void appendActivityLine(std::string_view msg) {
        activityLog.append(msg);
        activityLog.push_back('\n');
    }

    void clearActivity() { activityLog.clear(); }

    // ========================================================
    // FILE & WORKSPACE STATE
    // ========================================================

    void setCurrentFile(Path file) {
        currentFile = std::move(file);
        loggedNoActiveQrz = false;
        refreshFileState();
    }

    void setWorkDir(Path dir) {
        workDir = std::move(dir);
        refreshWorkspaceState();
    }

    void refreshFileState() {
        std::error_code ec;
        activeFileExists = !currentFile.empty() && std::filesystem::exists(currentFile, ec);
        activeFileExt = currentFile.extension().string();
    }

    void refreshWorkspaceState() {
        std::error_code ec;
        workspaceExists = !workDir.empty() && std::filesystem::is_directory(workDir, ec);
    }

    [[nodiscard]] bool hasActiveFile() const noexcept {
        return !currentFile.empty() && activeFileExists;
    }

    [[nodiscard]] bool hasActiveQrz() const noexcept {
        return hasActiveFile() && activeFileExt == ".qrz";
    }

    [[nodiscard]] bool hasActiveMqrz() const noexcept {
        return hasActiveFile() && activeFileExt == ".mqrz";
    }

    [[nodiscard]] bool hasActiveAifs() const noexcept {
        return hasActiveFile() && activeFileExt == ".aifs";
    }

    [[nodiscard]] bool hasWorkspace() const noexcept {
        return !workDir.empty() && workspaceExists;
    }

    // ========================================================
    // VALIDATION HELPERS
    // ========================================================

    void clearValidation() {
        validationExecuted = false;
        validationSuccessful = false;
        validatedFile.clear();
        validationChecks.clear();
        validationDiagnostics.clear();
        validationOutput.clear();
    }

    [[nodiscard]] std::size_t diagnosticCount(ValidationDiagnostic::Severity sev) const noexcept {
        std::size_t count = 0;
        for (const auto &d: validationDiagnostics) {
            if (d.severity == sev)
                ++count;
        }
        return count;
    }

    [[nodiscard]] std::size_t errorCount() const noexcept {
        return diagnosticCount(ValidationDiagnostic::Severity::Error);
    }

    [[nodiscard]] std::size_t warningCount() const noexcept {
        return diagnosticCount(ValidationDiagnostic::Severity::Warning);
    }

    // ========================================================
    // SIMULATION STATE
    // ========================================================

    [[nodiscard]] bool hasSimulation() const noexcept {
        return simulation.has_value() && simulation->success && !simulation->trace.empty();
    }

    void setSimulation(kiesel::sim::Result result) {
        simulation = std::move(result);
        if (hasSimulation()) {
            currentFrame = std::min(currentFrame, simulation->trace.size() - 1);
        } else {
            currentFrame = 0;
        }
    }

    void resetSimulation() {
        simulation.reset();
        currentFrame = 0;
    }

    void previousFrame() noexcept {
        if (hasSimulation() && currentFrame > 0)
            --currentFrame;
    }

    void nextFrame() noexcept {
        if (hasSimulation() && currentFrame + 1 < simulation->trace.size())
            ++currentFrame;
    }

    void firstFrame() noexcept { currentFrame = 0; }

    void lastFrame() noexcept {
        if (hasSimulation())
            currentFrame = simulation->trace.size() - 1;
    }

    void clampLayout(float minSidebar = 160.0f, float maxSidebar = 520.0f,
                     float minBottom = 100.0f, float maxBottom = 560.0f,
                     float minInspector = 180.0f, float maxInspector = 520.0f) noexcept {
        simSteps = std::max(1, simSteps);
        sidebarWidth = std::clamp(sidebarWidth, minSidebar, maxSidebar);
        bottomPanelHeight = std::clamp(bottomPanelHeight, minBottom, maxBottom);
        inspectorWidth = std::clamp(inspectorWidth, minInspector, maxInspector);
    }
};
