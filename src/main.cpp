#include "TextEditor.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "AppState.hpp"
#include "FileManager.hpp"
#include "KieselLang.hpp"
#include "ui/ConsolePanel.hpp"
#include "ui/EditorPanel.hpp"
#include "ui/ToolbarPanel.hpp"
#include "ui/WorkspacePanel.hpp"

#include <GLFW/glfw3.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;

// ============================================================
// CONFIGURATION
// ============================================================

static constexpr int DEFAULT_SIMULATION_STEPS = 10;

static constexpr const char *AVEREST_ENV = "AVEREST_PATH";

// ============================================================
// PROCESS RESULT
// ============================================================

struct CommandResult
{
    int exitCode = -1;
    bool started = false;
    bool terminatedBySignal = false;
    int signalNumber = 0;
    std::string output;
};

// ============================================================
// AVER​​EST EXECUTABLE DISCOVERY
// ============================================================

static fs::path findAverest()
{
    // 1. User-configured executable path
    const char *configured = std::getenv("AVEREST_PATH");

    if (configured && *configured) {
        fs::path p(configured);

        if (fs::exists(p) && fs::is_regular_file(p))
            return fs::absolute(p);
    }

    // 2. Common macOS installation locations
    const std::vector<fs::path> candidates = {"/usr/local/bin/AverestExe",
                                              "/opt/homebrew/bin/AverestExe",
                                              "/usr/bin/AverestExe",
                                              "/opt/local/bin/AverestExe"};

    for (const auto &p : candidates) {
        std::error_code ec;

        if (fs::exists(p, ec) && fs::is_regular_file(p, ec))
            return p;
    }

    // 3. Let execvp search PATH
    return "AverestExe";
}

// ============================================================
// SUBPROCESS EXECUTION
// ============================================================

static CommandResult runProcess(const fs::path &workingDirectory,
                                const fs::path &executable,
                                const std::vector<std::string> &arguments)
{
    CommandResult result;

    int pipeFD[2];

    if (pipe(pipeFD) != 0) {
        result.output = "Kiesel: Failed to create subprocess pipe: ";
        result.output += std::strerror(errno);
        result.output += "\n";
        return result;
    }

    pid_t pid = fork();

    if (pid < 0) {
        result.output = "Kiesel: Failed to fork subprocess: ";
        result.output += std::strerror(errno);
        result.output += "\n";

        close(pipeFD[0]);
        close(pipeFD[1]);

        return result;
    }

    if (pid == 0) {
        // Child process

        close(pipeFD[0]);

        dup2(pipeFD[1], STDOUT_FILENO);
        dup2(pipeFD[1], STDERR_FILENO);

        close(pipeFD[1]);

        if (!workingDirectory.empty()) {
            if (chdir(workingDirectory.c_str()) != 0) {
                dprintf(STDERR_FILENO,
                        "Kiesel: Cannot access working directory: %s\n",
                        std::strerror(errno));

                _exit(126);
            }
        }

        std::vector<char *> argv;

        argv.reserve(arguments.size() + 2);

        std::string executableString = executable.string();

        argv.push_back(executableString.data());

        std::vector<std::string> argumentStorage = arguments;

        for (auto &argument : argumentStorage)
            argv.push_back(argument.data());

        argv.push_back(nullptr);

        // Use execv for explicit paths, execvp for PATH lookup.
        if (executableString.find('/') != std::string::npos) {
            execv(executableString.c_str(), argv.data());
        } else {
            execvp(executableString.c_str(), argv.data());
        }

        dprintf(STDERR_FILENO, "Kiesel: Failed to execute Averest: %s\n", std::strerror(errno));

        _exit(127);
    }

    // Parent process

    result.started = true;

    close(pipeFD[1]);

    char buffer[4096];

    ssize_t bytesRead;

    while ((bytesRead = read(pipeFD[0], buffer, sizeof(buffer))) > 0) {
        result.output.append(buffer, static_cast<size_t>(bytesRead));
    }

    close(pipeFD[0]);

    int status = 0;

    pid_t waited;

    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);

    if (waited < 0) {
        result.output += "\nKiesel: Failed to wait for Averest.\n";
        return result;
    }

    if (WIFEXITED(status)) {
        result.exitCode = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result.terminatedBySignal = true;
        result.signalNumber = WTERMSIG(status);
        result.exitCode = -1;
    }

    return result;
}

// ============================================================
// FILE UTILITIES
// ============================================================

static fs::path getCurrentFilePath(const AppState &state)
{
    if (state.currentFile.empty())
        return {};

    fs::path file = state.currentFile;

    if (file.is_relative()) {
        fs::path workspaceFile = state.workDir / file;

        std::error_code ec;

        if (fs::exists(workspaceFile, ec))
            file = workspaceFile;
    }

    return fs::absolute(file).lexically_normal();
}

static bool saveEditor(AppState &state, TextEditor &editor)
{
    fs::path file = getCurrentFilePath(state);

    if (file.empty()) {
        state.consoleLog += "[Kiesel] No file selected. Cannot save.\n";

        return false;
    }

    std::ofstream output(file, std::ios::binary);

    if (!output.is_open()) {
        state.consoleLog += "[Kiesel] Failed to save: " + file.string() + "\n";

        return false;
    }

    std::string contents = editor.GetText();

    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));

    if (!output.good()) {
        state.consoleLog += "[Kiesel] Error writing source file.\n";

        return false;
    }

    output.close();

    state.consoleLog += "[Saved] " + file.filename().string() + "\n";

    return true;
}

static std::string readFile(const fs::path &file)
{
    std::ifstream input(file, std::ios::binary);

    if (!input.is_open())
        return {};

    std::ostringstream stream;

    stream << input.rdbuf();

    return stream.str();
}

static void refreshWorkspace(AppState &state)
{
    state.workspaceFiles = FileManager::listFiles(state.workDir);
}

// ============================================================
// AVER​​EST COMPILATION
// ============================================================

static bool compileQuartz(AppState &state, const fs::path &sourceFile)
{
    if (sourceFile.empty())
        return false;

    state.consoleLog += "\n--- Quartz Compilation ---\n";

    state.consoleLog += "[Kiesel] Source: " + sourceFile.filename().string() + "\n";

    fs::path averest = findAverest();

    std::vector<std::string> args = {"-qrz2aifs", sourceFile.filename().string()};

    state.consoleLog += "[Kiesel] Running Averest -qrz2aifs\n";

    CommandResult result = runProcess(sourceFile.parent_path(), averest, args);

    if (!result.output.empty())
        state.consoleLog += result.output;

    if (result.exitCode != 0) {
        state.consoleLog += "\n[Kiesel] Compilation failed. Exit code: "
                            + std::to_string(result.exitCode) + "\n";

        if (result.terminatedBySignal) {
            state.consoleLog += "[Kiesel] Compiler terminated by signal "
                                + std::to_string(result.signalNumber) + "\n";
        }

        refreshWorkspace(state);
        return false;
    }

    fs::path aifsFile = sourceFile.parent_path() / (sourceFile.stem().string() + ".aifs");

    if (!fs::exists(aifsFile)) {
        state.consoleLog += "[Kiesel] Averest returned success, but no AIFS file was generated.\n";

        refreshWorkspace(state);
        return false;
    }

    state.consoleLog += "[Kiesel] Compilation successful.\n";

    state.consoleLog += "[Generated] " + aifsFile.filename().string() + "\n";

    refreshWorkspace(state);

    return true;
}

// ============================================================
// AVER​​EST SIMULATION
// ============================================================

static void simulateCurrentFile(AppState &state,
                                TextEditor &editor,
                                int maxSteps = DEFAULT_SIMULATION_STEPS)
{
    fs::path sourceFile = getCurrentFilePath(state);

    if (sourceFile.empty()) {
        state.consoleLog += "[Kiesel] No active Quartz file.\n";

        return;
    }

    if (sourceFile.extension() != ".qrz") {
        state.consoleLog += "[Kiesel] Simulation requires a .qrz source file.\n";

        return;
    }

    // Always save before compilation.
    if (!saveEditor(state, editor))
        return;

    // Always compile the latest source.
    if (!compileQuartz(state, sourceFile)) {
        state.consoleLog += "[Kiesel] Simulation cancelled because compilation failed.\n";

        return;
    }

    fs::path aifsFile = sourceFile.parent_path() / (sourceFile.stem().string() + ".aifs");

    state.consoleLog += "\n--- Quartz Simulation ---\n";

    state.consoleLog += "[Kiesel] Simulating: " + aifsFile.filename().string() + "\n";

    fs::path averest = findAverest();

    std::vector<std::string> args = {"-simul",
                                     aifsFile.filename().string(),
                                     "-m",
                                     std::to_string(maxSteps),
                                     "-log"};

    state.consoleLog += "[Kiesel] Simulation steps: " + std::to_string(maxSteps) + "\n";

    CommandResult result = runProcess(aifsFile.parent_path(), averest, args);

    if (!result.output.empty()) {
        state.consoleLog += "\n--- Simulation Output ---\n";

        state.consoleLog += result.output;

        if (state.consoleLog.back() != '\n')
            state.consoleLog += '\n';
    }

    // Averest's -log option may produce a separate log file.
    fs::path logFile = aifsFile.parent_path() / (sourceFile.stem().string() + ".log");

    std::string logContents = readFile(logFile);

    if (!logContents.empty()) {
        state.consoleLog += "\n--- Simulation Log ---\n";

        state.consoleLog += logContents;

        if (state.consoleLog.back() != '\n')
            state.consoleLog += '\n';
    }

    if (result.exitCode == 0) {
        state.consoleLog += "\n[Kiesel] Simulation completed successfully.\n";
    } else {
        state.consoleLog += "\n[Kiesel] Simulation failed. Exit code: "
                            + std::to_string(result.exitCode) + "\n";

        if (result.terminatedBySignal) {
            state.consoleLog += "[Kiesel] Process terminated by signal "
                                + std::to_string(result.signalNumber) + "\n";
        }
    }

    refreshWorkspace(state);
}

// ============================================================
// MAIN APPLICATION
// ============================================================

int main()
{
    // --------------------------------------------------------
    // GLFW INITIALIZATION
    // --------------------------------------------------------

    if (!glfwInit())
        return -1;

    const char *glslVersion = "#version 150";

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);

    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);

    GLFWwindow *window = glfwCreateWindow(1360,
                                          860,
                                          "Kiesel IDE - Quartz / Averest (RPTU)",
                                          nullptr,
                                          nullptr);

    if (!window) {
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    // --------------------------------------------------------
    // IMGUI INITIALIZATION
    // --------------------------------------------------------

    IMGUI_CHECKVERSION();

    ImGui::CreateContext();

    ImGuiIO &io = ImGui::GetIO();

    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    io.ConfigMacOSXBehaviors = true;

    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glslVersion);

    // --------------------------------------------------------
    // APPLICATION STATE
    // --------------------------------------------------------

    AppState state;

    state.workDir = fs::absolute(fs::current_path());

    state.workspaceFiles = FileManager::listFiles(state.workDir);

    for (const auto &file : state.workspaceFiles) {
        if (file.extension() == ".qrz") {
            state.currentFile = file;
            break;
        }
    }

    state.consoleLog = "Kiesel IDE ready.\n"
                       "Quartz / Averest 3.5.1.0\n"
                       "F5: Compile and Simulate\n"
                       "Select a .qrz file or create a new one.\n";

    // --------------------------------------------------------
    // AVER​​EST DETECTION
    // --------------------------------------------------------

    fs::path averest = findAverest();

    state.consoleLog += "[Kiesel] Averest executable: " + averest.string() + "\n";

    // --------------------------------------------------------
    // EDITOR INITIALIZATION
    // --------------------------------------------------------

    TextEditor editor;

    editor.SetLanguageDefinition(GetQuartzLanguageDefinition());

    editor.SetPalette(TextEditor::GetDarkPalette());

    if (!state.currentFile.empty()) {
        editor.SetText(FileManager::readFile(state.currentFile));
    }

    // --------------------------------------------------------
    // KEYBOARD SHORTCUT STATE
    // --------------------------------------------------------

    bool f5WasPressed = false;

    // --------------------------------------------------------
    // MAIN EVENT LOOP
    // --------------------------------------------------------

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        // ----------------------------------------------------
        // F5: COMPILE AND SIMULATE
        // ----------------------------------------------------

        bool f5Pressed = glfwGetKey(window, GLFW_KEY_F5) == GLFW_PRESS;

        if (f5Pressed && !f5WasPressed) {
            simulateCurrentFile(state, editor, DEFAULT_SIMULATION_STEPS);
        }

        f5WasPressed = f5Pressed;

        // ----------------------------------------------------
        // IMGUI FRAME
        // ----------------------------------------------------

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();

        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));

        ImGui::SetNextWindowSize(io.DisplaySize);

        ImGuiWindowFlags rootFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
                                     | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse;

        ImGui::Begin("KieselRoot", nullptr, rootFlags);

        // ----------------------------------------------------
        // TOOLBAR
        // ----------------------------------------------------

        ToolbarPanel::render(state, editor);

        ImGui::Separator();

        // ----------------------------------------------------
        // WORKSPACE LAYOUT
        // ----------------------------------------------------

        const float totalWidth = ImGui::GetContentRegionAvail().x;

        const float sidebarWidth = 240.0f;

        const float rightWidth = totalWidth - sidebarWidth - ImGui::GetStyle().ItemSpacing.x;

        const float totalHeight = ImGui::GetContentRegionAvail().y;

        const float editorHeight = totalHeight * 0.65f;

        // ----------------------------------------------------
        // SIDEBAR
        // ----------------------------------------------------

        WorkspacePanel::render(state, editor, sidebarWidth);

        ImGui::SameLine();

        // ----------------------------------------------------
        // EDITOR AND CONSOLE
        // ----------------------------------------------------

        ImGui::BeginChild("RightColumn", ImVec2(rightWidth, 0), false, ImGuiWindowFlags_NoScrollbar);

        EditorPanel::render(state, editor, window, editorHeight);

        ConsolePanel::render(state, window);

        ImGui::EndChild();

        ImGui::End();

        // ----------------------------------------------------
        // RENDER
        // ----------------------------------------------------

        ImGui::Render();

        int displayWidth = 0;
        int displayHeight = 0;

        glfwGetFramebufferSize(window, &displayWidth, &displayHeight);

        glViewport(0, 0, displayWidth, displayHeight);

        glClearColor(0.10f, 0.11f, 0.14f, 1.0f);

        glClear(GL_COLOR_BUFFER_BIT);

        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    // --------------------------------------------------------
    // CLEANUP
    // --------------------------------------------------------

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();

    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;
}
