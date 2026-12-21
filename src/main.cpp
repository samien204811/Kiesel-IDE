#define GL_SILENCE_DEPRECATION
#include "TextEditor.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "ui/ToolbarPanel.hpp"
#include "ui/SplashScreen.hpp"

#include "AIFSLanguage.hpp"
#include "AppIcon.hpp"
#include "AppState.hpp"
#include "CodeFormatter.hpp"
#include "FileManager.hpp"
#include "KieselLang.hpp"
#include "LogLanguage.hpp"
#include "simulator/AIFSSimulator.hpp"
#include "ui/ConsolePanel.hpp"
#include "ui/EditorPanel.hpp"
#include "ui/WorkspacePanel.hpp"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "SimulationController.hpp"
#include "ui/AIFSVisualizerPanel.hpp"
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;

// ============================================================
// CONFIGURATION
// ============================================================

static constexpr int DEFAULT_SIMULATION_STEPS = 10;

// ============================================================
// PROCESS RESULT
// ============================================================

struct CommandResult {
    int exitCode = -1;
    bool started = false;
    bool terminatedBySignal = false;
    int signalNumber = 0;
    std::string output;
};

// ============================================================
// AVEREST EXECUTABLE DISCOVERY
// ============================================================

static fs::path findExistingFile(const fs::path &candidate) {
    std::error_code ec;
    if (!candidate.empty() && fs::exists(candidate, ec) && fs::is_regular_file(candidate, ec)) {
        return fs::absolute(candidate, ec);
    }
    return {};
}

static fs::path findAverest() {
#if defined(__APPLE__)
    constexpr const char *kExeName = "AverestExe";
#elif defined(_WIN32)
    constexpr const char *kExeName = "AverestExe.exe";
#else
    constexpr const char *kExeName = "AverestExe";
#endif

    // 1. User-configured executable path
    if (const char *configured = std::getenv("AVEREST_PATH"); configured && *configured) {
        fs::path p(configured);
        if (fs::is_directory(p)) {
            p /= kExeName;
        }
        if (fs::path found = findExistingFile(p); !found.empty()) {
            return found;
        }
    }

    // 2. Platform-specific common installation locations (macOS first, Windows second)
    std::vector<fs::path> candidates;

#if defined(__APPLE__)
    candidates = {
        fs::path("/opt/homebrew/bin") / kExeName,
        fs::path("/usr/local/bin") / kExeName,
        fs::path("/opt/local/bin") / kExeName,
        fs::path("/usr/bin") / kExeName,
    };
    if (const char *home = std::getenv("HOME"); home && *home) {
        candidates.push_back(fs::path(home) / ".local" / "bin" / kExeName);
        candidates.push_back(fs::path(home) / "Applications" / "Averest" / "bin" / kExeName);
    }
#elif defined(_WIN32)
    if (const char *localAppData = std::getenv("LOCALAPPDATA"); localAppData && *localAppData) {
        candidates.push_back(fs::path(localAppData) / "Programs" / "Averest" / kExeName);
        candidates.push_back(fs::path(localAppData) / "Averest" / kExeName);
    }
    if (const char *programFiles = std::getenv("ProgramFiles"); programFiles && *programFiles) {
        candidates.push_back(fs::path(programFiles) / "Averest" / kExeName);
    }
    if (const char *programFilesX86 = std::getenv("ProgramFiles(x86)");
        programFilesX86 && *programFilesX86) {
        candidates.push_back(fs::path(programFilesX86) / "Averest" / kExeName);
    }
#else
    // Linux & other POSIX systems
    candidates = {
        fs::path("/usr/local/bin") / kExeName,
        fs::path("/usr/bin") / kExeName,
        fs::path("/snap/bin") / kExeName,
    };
    if (const char *home = std::getenv("HOME"); home && *home) {
        candidates.push_back(fs::path(home) / ".local" / "bin" / kExeName);
        candidates.push_back(fs::path(home) / "bin" / kExeName);
    }
#endif

    for (const auto &p: candidates) {
        if (fs::path found = findExistingFile(p); !found.empty()) {
            return found;
        }
    }

    // 3. Let OS / process spawner search PATH
    return kExeName;
}

// ============================================================
// SUBPROCESS EXECUTION
// ============================================================

static CommandResult runProcess(const fs::path &workingDirectory,
                                const fs::path &executable,
                                const std::vector<std::string> &arguments) {
    CommandResult result;

    int pipeFD[2];

    if (pipe(pipeFD) != 0) {
        result.output = "Kiesel: Failed to create subprocess pipe: ";
        result.output += std::strerror(errno);
        result.output += '\n';
        return result;
    }

    pid_t pid = fork();

    if (pid < 0) {
        result.output = "Kiesel: Failed to fork subprocess: ";
        result.output += std::strerror(errno);
        result.output += '\n';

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

        for (auto &argument: argumentStorage)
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

static fs::path getCurrentFilePath(const AppState &state) {
    if (state.currentFile.empty())
        return {};

    fs::path file = state.currentFile;
    if (file.is_relative() && !state.workDir.empty()) {
        file = state.workDir / file;
    }

    return fs::weakly_canonical(file);
}

static std::string readFile(const fs::path &file) {
    std::ifstream input(file, std::ios::binary);

    if (!input.is_open())
        return {};

    std::ostringstream stream;

    stream << input.rdbuf();

    return stream.str();
}

static void refreshWorkspace(AppState &state) {
    state.workspaceFiles = FileManager::listFiles(state.workDir);
}

static bool saveEditor(AppState &state, TextEditor &editor) {
    fs::path file = getCurrentFilePath(state);

    if (file.empty()) {
        state.consoleLog += "[Kiesel] No file selected. Cannot save.\n";
        return false;
    }

    const auto cursor = editor.GetCursorPosition();
    std::string contents = editor.GetText();

    if (file.extension() == ".qrz") {
        contents = CodeFormatter::format(contents, file);
    }

    state.consoleLog += "[Formatter] Formatter executed for: " + file.filename().string() + "\n";

    if (contents == editor.GetText())
        state.consoleLog += "[Formatter] No changes produced.\n";
    else
        state.consoleLog += "[Formatter] Formatting changes detected.\n";

    std::ofstream output(file, std::ios::binary);

    if (!output.is_open()) {
        state.consoleLog += "[Kiesel] Failed to save: " + file.string() + "\n";
        return false;
    }

    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));

    if (!output.good()) {
        state.consoleLog += "[Kiesel] Error writing source file.\n";
        return false;
    }

    output.close();

    // Refresh editor buffer from the saved file on disk and restore cursor
    editor.SetText(readFile(file));

    const int maxLine = std::max(0, editor.GetTotalLines() - 1);
    const int targetLine = std::clamp(cursor.mLine, 0, maxLine);
    editor.SetCursorPosition(TextEditor::Coordinates(targetLine, 0));
    const int lineLen = static_cast<int>(editor.GetCurrentLineText().size());
    editor.SetCursorPosition(
        TextEditor::Coordinates(targetLine, std::clamp(cursor.mColumn, 0, lineLen)));

    refreshWorkspace(state);

    state.consoleLog += "[Saved] " + file.filename().string() + "\n";

    return true;
}

// ============================================================
// AVER​​EST COMPILATION
// ============================================================

static bool compileQuartz(AppState &state, const fs::path &sourceFile) {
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
// KIESEL NATIVE AIFS SIMULATION
// ============================================================

static void simulateCurrentFile(AppState &state,
                                TextEditor &editor,
                                int maxSteps = DEFAULT_SIMULATION_STEPS) {
    fs::path sourceFile = getCurrentFilePath(state);

    if (sourceFile.empty()) {
        state.consoleLog += "[Kiesel] No active Quartz file.\n";
        return;
    }

    if (sourceFile.extension() != ".qrz") {
        state.consoleLog += "[Kiesel] Simulation requires a .qrz source file.\n";
        return;
    }

    if (!saveEditor(state, editor))
        return;

    // Step 1: Compile Quartz into AIFS using Averest.
    if (!compileQuartz(state, sourceFile)) {
        state.consoleLog += "[Kiesel] Compilation failed. Simulation aborted.\n";
        return;
    }

    fs::path aifsFile = sourceFile.parent_path() / (sourceFile.stem().string() + ".aifs");

    if (!fs::exists(aifsFile)) {
        state.consoleLog += "[Kiesel] AIFS file not found: " + aifsFile.string() + "\n";
        return;
    }

    // Step 2: Run the native Kiesel simulator.
    state.consoleLog += "\n--- Kiesel Native Simulation ---\n";
    state.consoleLog += "[Kiesel] Input: " + aifsFile.filename().string() + "\n";
    state.consoleLog += "[Kiesel] Steps: " + std::to_string(maxSteps) + "\n";

    try {
        auto result = kiesel::sim::AIFSSimulator::run(aifsFile,
                                                      static_cast<size_t>(std::max(0, maxSteps)));

        // Step 3: Display the execution trace.
        std::string trace = formatTrace(result);

        state.consoleLog += "\n--- Execution Trace ---\n";
        state.consoleLog += trace;

        // Step 4: Save the trace to a real log file.
        fs::path logFile = sourceFile.parent_path() / (sourceFile.stem().string() + ".log");

        std::ofstream output(logFile, std::ios::binary);

        if (output.is_open()) {
            output << trace;
            output.close();
            state.consoleLog += "\n[Kiesel] Log saved: " + logFile.filename().string() + "\n";
        } else {
            state.consoleLog += "\n[Kiesel] Could not write simulation log.\n";
        }
    } catch (const std::exception &e) {
        state.consoleLog += "\n[Kiesel] Simulation error: ";
        state.consoleLog += e.what();
        state.consoleLog += '\n';
    }

    refreshWorkspace(state);
}

// ============================================================
// MAIN APPLICATION
// ============================================================
static ImFont *gEditorFont = nullptr;

static void updateEditorLanguage(const fs::path &file, TextEditor &editor) {
    const std::string extension = file.extension().string();

    if (extension == ".qrz") {
        editor.SetLanguageDefinition(GetQuartzLanguageDefinition());
    } else if (extension == ".aifs") {
        editor.SetLanguageDefinition(GetAIFSLanguageDefinition());
    } else if (extension == ".log") {
        editor.SetLanguageDefinition(GetLogLanguageDefinition());
    }
}

static void handleSaveShortcut(AppState &state, TextEditor &editor, GLFWwindow *window = nullptr) {
    if (state.currentFile.empty())
        return;

    bool saveChord = false;

#if defined(IMGUI_VERSION_NUM) && IMGUI_VERSION_NUM >= 18900
    saveChord = ImGui::IsKeyChordPressed(ImGuiMod_Super | ImGuiKey_S);
#else
    ImGuiIO &io = ImGui::GetIO();
    saveChord = io.KeySuper && ImGui::IsKeyPressed(ImGuiKey_S, false);
#endif

    if (!saveChord && window != nullptr) {
        static bool prevSaveDown = false;
        const bool superDown =
                glfwGetKey(window, GLFW_KEY_LEFT_SUPER) == GLFW_PRESS ||
                glfwGetKey(window, GLFW_KEY_RIGHT_SUPER) == GLFW_PRESS;
        const bool sDown = glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS;
        const bool saveDown = superDown && sDown;
        saveChord = saveDown && !prevSaveDown;
        prevSaveDown = saveDown;
    }

    if (saveChord) {
        ToolbarPanel::requestSave();
    }
}

int main() {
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

    GLFWwindow *window = glfwCreateWindow(1360, 860, "Kiesel IDE - Quartz", nullptr, nullptr);

    if (!window) {
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    applyAppIcon(window);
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

    namespace fs = std::filesystem;

    fs::path assetPath = fs::absolute("assets");

    // ----------------------------------------------------
    // KIESEL UI FONT (INTER)
    // ----------------------------------------------------

    ImFont *uiFont
            = io.Fonts->AddFontFromFileTTF((assetPath / "fonts/Inter-Regular.ttf").string().c_str(),
                                           16.0f);

    if (uiFont)
        io.FontDefault = uiFont;

    // ----------------------------------------------------
    // FONT AWESOME ICON FONT (MERGED INTO INTER)
    // ----------------------------------------------------

    static const ImWchar iconRanges[] = {0xf000, 0xf8ff, 0};

    ImFontConfig iconConfig;
    iconConfig.MergeMode = true;
    iconConfig.PixelSnapH = true;
    iconConfig.GlyphMinAdvanceX = 16.0f;

    io.Fonts->AddFontFromFileTTF((assetPath / "fonts/fa-solid-900.ttf").string().c_str(),
                                 15.0f,
                                 &iconConfig,
                                 iconRanges);

    // ----------------------------------------------------
    // CODE EDITOR FONT (JETBRAINS MONO)
    // ----------------------------------------------------

    gEditorFont = io.Fonts->AddFontFromFileTTF((assetPath / "fonts/JetBrainsMono-Regular.ttf")
                                               .string()
                                               .c_str(),
                                               17.0f);

    // ----------------------------------------------------
    // KIESEL DARK THEME
    // ----------------------------------------------------

    ImGuiStyle &style = ImGui::GetStyle();

    // Rounded geometry
    style.WindowRounding = 10.0f;
    style.ChildRounding = 9.0f;
    style.FrameRounding = 7.0f;
    style.PopupRounding = 9.0f;
    style.ScrollbarRounding = 9.0f;
    style.GrabRounding = 7.0f;
    style.TabRounding = 7.0f;

    // Spacing
    style.WindowPadding = ImVec2(12.0f, 10.0f);
    style.FramePadding = ImVec2(10.0f, 7.0f);
    style.ItemSpacing = ImVec2(9.0f, 7.0f);
    style.ItemInnerSpacing = ImVec2(7.0f, 5.0f);
    style.IndentSpacing = 20.0f;

    // Softer borders
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;
    style.TabBorderSize = 0.0f;

    // Softer dark palette
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.075f, 0.085f, 0.105f, 1.0f);

    style.Colors[ImGuiCol_ChildBg] = ImVec4(0.085f, 0.095f, 0.115f, 1.0f);

    style.Colors[ImGuiCol_PopupBg] = ImVec4(0.105f, 0.115f, 0.140f, 0.98f);

    style.Colors[ImGuiCol_Border] = ImVec4(0.19f, 0.21f, 0.25f, 0.65f);

    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.13f, 0.15f, 0.18f, 1.0f);

    style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.19f, 0.22f, 0.27f, 1.0f);

    style.Colors[ImGuiCol_FrameBgActive] = ImVec4(0.22f, 0.26f, 0.32f, 1.0f);

    style.Colors[ImGuiCol_Button] = ImVec4(0.15f, 0.18f, 0.23f, 1.0f);

    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.23f, 0.29f, 0.37f, 1.0f);

    style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.19f, 0.35f, 0.48f, 1.0f);

    style.Colors[ImGuiCol_Header] = ImVec4(0.15f, 0.20f, 0.27f, 1.0f);

    style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.20f, 0.27f, 0.36f, 1.0f);

    style.Colors[ImGuiCol_HeaderActive] = ImVec4(0.19f, 0.32f, 0.43f, 1.0f);

    style.Colors[ImGuiCol_Separator] = ImVec4(0.19f, 0.22f, 0.27f, 1.0f);

    style.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0.07f, 0.08f, 0.10f, 1.0f);

    style.Colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.25f, 0.29f, 0.35f, 1.0f);

    style.Colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.33f, 0.39f, 0.47f, 1.0f);

    style.Colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.38f, 0.46f, 0.56f, 1.0f);

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glslVersion);

    // --------------------------------------------------------
    // APPLICATION STATE
    // --------------------------------------------------------

    AppState state;

    state.workDir = fs::absolute(fs::current_path());

    state.workspaceFiles = FileManager::listFiles(state.workDir);

    for (const auto &file: state.workspaceFiles) {
        if (file.extension() == ".qrz") {
            state.currentFile = file;
            break;
        }
    }

    state.consoleLog = "Kiesel IDE ready.\n"
            "Quartz / Averest 3.5.1.0\n"
            "F5: Compile and Simulate\n"
            "Select a .qrz file or create a new one.\n";

    state.activityLog =
            "KieselIDE ready\n"
            "Quartz / Averest toolchain initialized\n";

    // --------------------------------------------------------
    // AVER​​EST DETECTION
    // --------------------------------------------------------

    fs::path averest = findAverest();

    state.consoleLog += "[Kiesel] Averest executable: " + averest.string() + "\n";
    state.appendActivity(
        "[Info] Averest: " + averest.filename().string() + "\n"
    );

    // --------------------------------------------------------
    // EDITOR INITIALIZATION
    // --------------------------------------------------------

    TextEditor editor;

    updateEditorLanguage(state.currentFile, editor);

    fs::path lastLanguageFile = state.currentFile;

    TextEditor::Palette github = TextEditor::GetDarkPalette();

    github[(int) TextEditor::PaletteIndex::Default] = IM_COL32(230, 237, 243, 255);

    github[(int) TextEditor::PaletteIndex::Keyword] = IM_COL32(255, 123, 114, 255);

    github[(int) TextEditor::PaletteIndex::PreprocIdentifier] = IM_COL32(255, 166, 87, 255);

    github[(int) TextEditor::PaletteIndex::Number] = IM_COL32(121, 160, 255, 255);

    github[(int) TextEditor::PaletteIndex::KnownIdentifier] = IM_COL32(86, 212, 221, 255);

    github[(int) TextEditor::PaletteIndex::String] = IM_COL32(165, 214, 255, 255);

    github[(int) TextEditor::PaletteIndex::CharLiteral] = IM_COL32(165, 214, 255, 255);

    github[(int) TextEditor::PaletteIndex::Comment] = IM_COL32(139, 148, 158, 255);

    github[(int) TextEditor::PaletteIndex::MultiLineComment] = IM_COL32(139, 148, 158, 255);

    github[(int) TextEditor::PaletteIndex::Identifier] = IM_COL32(230, 237, 243, 255);

    github[(int) TextEditor::PaletteIndex::Preprocessor] = IM_COL32(255, 166, 87, 255);

    github[(int) TextEditor::PaletteIndex::Punctuation] = IM_COL32(230, 237, 243, 255);

    github[(int) TextEditor::PaletteIndex::Background] = IM_COL32(13, 17, 23, 255);

    github[(int) TextEditor::PaletteIndex::Cursor] = IM_COL32(230, 237, 243, 255);

    github[(int) TextEditor::PaletteIndex::Selection] = IM_COL32(56, 95, 140, 128);

    github[(int) TextEditor::PaletteIndex::LineNumber] = IM_COL32(110, 118, 129, 255);

    github[(int) TextEditor::PaletteIndex::CurrentLineFill] = IM_COL32(22, 27, 34, 255);

    github[(int) TextEditor::PaletteIndex::CurrentLineFillInactive] = IM_COL32(22, 27, 34, 255);

    editor.SetPalette(github);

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

    // SPLASHSCREEN
    bool splashActive = true;

    while (!glfwWindowShouldClose(window)) {
        handleSaveShortcut(state, editor);
        glfwPollEvents();

        // ----------------------------------------------------
        // F5: COMPILE AND SIMULATE
        // ----------------------------------------------------

        bool f5Pressed = glfwGetKey(window, GLFW_KEY_F5) == GLFW_PRESS;

        if (f5Pressed && !f5WasPressed) {
            SimulationController::simulate(state, editor);
        }

        f5WasPressed = f5Pressed;

        // ----------------------------------------------------
        // IMGUI FRAME
        // ----------------------------------------------------

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();

        ImGui::NewFrame();
        if (splashActive) {
            splashActive = SplashScreen::render(uiFont);

            ImGui::Render();

            int displayWidth, displayHeight;
            glfwGetFramebufferSize(window, &displayWidth, &displayHeight);

            glViewport(0, 0, displayWidth, displayHeight);
            glClearColor(0.055f, 0.065f, 0.085f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);

            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            glfwSwapBuffers(window);
            continue;
        }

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

        // ----------------------------------------------------
        // VSCODE-STYLE APPLICATION LAYOUT
        // ----------------------------------------------------

        const float totalHeight = ImGui::GetContentRegionAvail().y;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;

        // ----------------------------------------------------
        // ACTIVITY BAR
        // ----------------------------------------------------

        if (state.showActivityBar) {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 8.0f));
            ImGui::BeginChild("ActivityBar", ImVec2(48.0f, 0.0f), false);
            ImGui::PopStyleVar();

            const char *icons[] = {
                "\xef\x81\xbc", // Explorer
                "\xef\x80\x82", // Search
                "\xef\x84\xa6", // Source Control
                "\xef\x86\x88" // Debug
            };

            const char *tooltips[] = {"Explorer", "Search", "Source Control", "Run and Debug"};

            const AppState::SidebarView views[] = {
                AppState::SidebarView::Explorer,
                AppState::SidebarView::Search,
                AppState::SidebarView::SourceControl,
                AppState::SidebarView::Debug
            };

            for (int i = 0; i < 4; ++i) {
                const bool active = state.activeSidebar == views[i];

                const float buttonSize = 42.0f;
                const float x = (ImGui::GetWindowWidth() - buttonSize) * 0.5f;

                ImGui::SetCursorPosX(x);

                const ImVec2 pos = ImGui::GetCursorScreenPos();
                const float height = 42.0f;

                ImGui::PushID(i);

                ImGui::InvisibleButton("ActivityButton", ImVec2(buttonSize, height));

                const bool hovered = ImGui::IsItemHovered();

                if (ImGui::IsItemClicked()) {
                    state.activeSidebar = views[i];
                    state.showSidebar = true;
                }

                ImDrawList *draw = ImGui::GetWindowDrawList();

                if (active || hovered) {
                    draw->AddRectFilled(pos,
                                        ImVec2(pos.x + buttonSize, pos.y + height),
                                        active
                                            ? IM_COL32(35, 54, 76, 255)
                                            : IM_COL32(40, 45, 55, 180),
                                        7.0f);
                }

                if (active) {
                    draw->AddRectFilled(ImVec2(pos.x, pos.y + 9.0f),
                                        ImVec2(pos.x + 3.0f, pos.y + height - 9.0f),
                                        IM_COL32(80, 165, 245, 255),
                                        2.0f);
                }

                const ImVec2 textSize = ImGui::CalcTextSize(icons[i]);

                const ImVec2 textPos(pos.x + (buttonSize - textSize.x) * 0.5f,
                                     pos.y + (height - textSize.y) * 0.5f);

                draw->AddText(textPos,
                              active ? IM_COL32(235, 240, 250, 255) : IM_COL32(155, 165, 180, 255),
                              icons[i]);

                if (hovered)
                    ImGui::SetTooltip("%s", tooltips[i]);

                ImGui::PopID();
            }

            ImGui::EndChild();
            ImGui::SameLine(0.0f, 0.0f);
        }

        // ----------------------------------------------------
        // EXPLORER SIDEBAR
        // ----------------------------------------------------

        if (state.showSidebar) {
            WorkspacePanel::render(state, editor, state.sidebarWidth);

            ImGui::SameLine(0.0f, 0.0f);

            // Resizable sidebar divider
            ImGui::InvisibleButton("SidebarResize", ImVec2(5.0f, totalHeight));

            if (ImGui::IsItemActive()) {
                state.sidebarWidth += ImGui::GetIO().MouseDelta.x;

                state.sidebarWidth = std::clamp(state.sidebarWidth, 150.0f, 450.0f);
            }

            if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            }

            ImGui::SameLine(0.0f, 0.0f);
        }

        // ----------------------------------------------------
        // MAIN EDITOR AND BOTTOM PANEL
        // ----------------------------------------------------

        ImGui::BeginChild("MainWorkspace", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_NoScrollbar);

        const float workspaceHeight = ImGui::GetContentRegionAvail().y;
        const float splitterHeight = 6.0f;
        const float minimumEditorHeight = 180.0f;
        const float minimumConsoleHeight = 100.0f;

        float editorHeight = workspaceHeight;

        if (state.showBottomPanel) {
            // Keep the console height within sensible limits.
            state.bottomPanelHeight = std::clamp(state.bottomPanelHeight,
                                                 minimumConsoleHeight,
                                                 std::max(minimumConsoleHeight,
                                                          workspaceHeight - minimumEditorHeight
                                                          - splitterHeight));

            editorHeight = workspaceHeight - state.bottomPanelHeight - splitterHeight;
        }

        // ----------------------------------------------------
        // EDITOR
        // ----------------------------------------------------

        // ----------------------------------------------------
        // WORKSPACE TABS
        // ----------------------------------------------------

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                            ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.0f));
        ImGui::BeginChild("WorkspaceTabs",
                          ImVec2(0.0f, 38.0f),
                          false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        if (ImGui::BeginTabBar("MainWorkspaceTabBar")) {
            const ImGuiTabItemFlags editorFlags = (state.activeWorkspaceView
                                                   == AppState::WorkspaceView::Editor)
                                                      ? ImGuiTabItemFlags_SetSelected
                                                      : ImGuiTabItemFlags_None;

            const ImGuiTabItemFlags vizFlags = (state.activeWorkspaceView
                                                == AppState::WorkspaceView::AIFSVisualizer)
                                                   ? ImGuiTabItemFlags_SetSelected
                                                   : ImGuiTabItemFlags_None;

            // Only force SetSelected on the frame where state changed externally
            static AppState::WorkspaceView lastSyncedView = state.activeWorkspaceView;
            const bool externalChange = (state.activeWorkspaceView != lastSyncedView);

            if (ImGui::BeginTabItem("  Quartz Editor  ",
                                    nullptr,
                                    externalChange ? editorFlags : ImGuiTabItemFlags_None)) {
                state.activeWorkspaceView = AppState::WorkspaceView::Editor;
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("  AIFS Visualizer  ",
                                    nullptr,
                                    externalChange ? vizFlags : ImGuiTabItemFlags_None)) {
                state.activeWorkspaceView = AppState::WorkspaceView::AIFSVisualizer;
                ImGui::EndTabItem();
            }

            lastSyncedView = state.activeWorkspaceView;

            ImGui::EndTabBar();
        }

        ImGui::EndChild();
        ImGui::PopStyleVar();

        // ----------------------------------------------------
        // ACTIVE WORKSPACE VIEW
        // ----------------------------------------------------

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                            ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.0f));
        if (state.currentFile != lastLanguageFile) {
            updateEditorLanguage(state.currentFile, editor);
            lastLanguageFile = state.currentFile;
        }

        if (state.activeWorkspaceView == AppState::WorkspaceView::Editor) {
            EditorPanel::render(state, editor, window, editorHeight - 38.0f, gEditorFont);
        } else {
            const fs::path currentFile = getCurrentFilePath(state);
            const std::string ext = currentFile.extension().string();
            const bool isQuartz = (ext == ".qrz");
            const bool isAifs = (ext == ".aifs");

            if (!currentFile.empty() && (isQuartz || isAifs)) {
                const fs::path aifsFile = isAifs
                                              ? currentFile
                                              : (currentFile.parent_path()
                                                 / (currentFile.stem().string() + ".aifs"));

                AIFSVisualizerPanel::render(state, aifsFile);
            } else {
                ImGui::BeginChild("AIFSVisualizerEmpty",
                                  ImVec2(0.0f, editorHeight - 38.0f),
                                  true,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

                ImGui::TextDisabled(
                    "Select a .qrz or .aifs file to inspect its AIFS representation.");

                ImGui::EndChild();
            }
        }

        ImGui::PopStyleVar();
        // ----------------------------------------------------
        // RESIZABLE CONSOLE SPLITTER
        // ----------------------------------------------------

        if (state.showBottomPanel) {
            ImGui::InvisibleButton("ConsoleResizeSplitter", ImVec2(-1.0f, splitterHeight));

            const bool hovered = ImGui::IsItemHovered();
            const bool active = ImGui::IsItemActive();

            if (active) {
                // Dragging down reduces console height.
                state.bottomPanelHeight -= ImGui::GetIO().MouseDelta.y;

                state.bottomPanelHeight = std::clamp(state.bottomPanelHeight,
                                                     minimumConsoleHeight,
                                                     std::max(minimumConsoleHeight,
                                                              workspaceHeight - minimumEditorHeight
                                                              - splitterHeight));
            }

            ImDrawList *draw = ImGui::GetWindowDrawList();

            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();

            const ImU32 splitterColor = active
                                            ? IM_COL32(80, 165, 245, 255)
                                            : hovered
                                                  ? IM_COL32(100, 145, 190, 220)
                                                  : IM_COL32(55, 65, 80, 180);

            // Horizontal divider.
            draw->AddRectFilled(ImVec2(min.x, min.y + 2.0f),
                                ImVec2(max.x, max.y - 2.0f),
                                splitterColor,
                                2.0f);

            if (hovered || active) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
            }

            // Console
            ConsolePanel::render(state, window);
        }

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
