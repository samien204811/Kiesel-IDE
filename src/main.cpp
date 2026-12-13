#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "TextEditor.h"
#include "KieselLang.hpp"
#include "Toolchain.hpp"

#include <GLFW/glfw3.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

static std::string loadTextFile(const fs::path& p) {
    std::ifstream in(p);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static bool saveTextFile(const fs::path& p, const std::string& content) {
    std::ofstream out(p);
    if (!out) return false;
    out << content;
    return true;
}

int main() {
    if (!glfwInit()) return -1;

    const char* glsl_version = "#version 150";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);

    GLFWwindow* window = glfwCreateWindow(1360, 860, "Kiesel IDE - Quartz / Averest (RPTU)", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);

    fs::path workDir = fs::current_path();
    fs::path currentFile = workDir / "example.qrz";

    TextEditor editor;
    editor.SetLanguageDefinition(GetQuartzLanguageDefinition());
    editor.SetPalette(TextEditor::GetDarkPalette());

    if (fs::exists(currentFile)) {
        editor.SetText(loadTextFile(currentFile));
    } else {
        editor.SetText(
            "module Counter(input bool rst, output nat cnt) {\n"
            "    loop {\n"
            "        if rst then\n"
            "            next(cnt) = 0;\n"
            "        else\n"
            "            next(cnt) = cnt + 1;\n"
            "        pause;\n"
            "    }\n"
            "}\n"
        );
    }

    AverestToolchain toolchain;
    std::string consoleLog = "Kiesel IDE ready. Use Save, Compile, Simulate, CFG, or DPN.\n";
    int simSteps = 5;

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGuiWindowFlags rootFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_MenuBar;

        ImGui::Begin("KieselIDEWorkspace", nullptr, rootFlags);

        if (ImGui::BeginMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::MenuItem("Save (example.qrz)")) {
                    bool ok = saveTextFile(currentFile, editor.GetText());
                    consoleLog += ok ? ("[Saved] " + currentFile.string() + "\n")
                                     : "[Error] Failed to save file.\n";
                }
                ImGui::EndMenu();
            }
            ImGui::EndMenuBar();
        }

        std::string stem = currentFile.stem().string();
        std::string qrzName = currentFile.filename().string();

        if (ImGui::Button("Save")) {
            bool ok = saveTextFile(currentFile, editor.GetText());
            consoleLog += ok ? ("[Saved] " + qrzName + "\n") : "[Error] Save failed.\n";
        }
        ImGui::SameLine();

        if (ImGui::Button("Compile (-qrz2aifs)")) {
            saveTextFile(currentFile, editor.GetText());
            auto res = toolchain.runCommand("-qrz2aifs " + qrzName, workDir.string());
            consoleLog += "\n--- Compile (-qrz2aifs) [exit " + std::to_string(res.exitCode) + "] ---\n" + res.output;
        }
        ImGui::SameLine();

        ImGui::SetNextItemWidth(70);
        ImGui::InputInt("Steps", &simSteps);
        if (simSteps < 1) simSteps = 1;
        ImGui::SameLine();

        if (ImGui::Button("Simulate")) {
            saveTextFile(currentFile, editor.GetText());
            std::string cmd = "-simul " + qrzName + " -all -log -m " + std::to_string(simSteps);
            auto res = toolchain.runCommand(cmd, workDir.string());
            consoleLog += "\n--- Simulate [exit " + std::to_string(res.exitCode) + "] ---\n" + res.output;
            std::string logData = AverestToolchain::readFileIfExists(workDir / (stem + ".log"));
            if (!logData.empty()) {
                consoleLog += "\n[" + stem + ".log]\n" + logData + "\n";
            }
        }
        ImGui::SameLine();

        if (ImGui::Button("CFG (.dot)")) {
            saveTextFile(currentFile, editor.GetText());
            auto r1 = toolchain.runCommand("-qrz2aifs " + qrzName, workDir.string());
            auto r2 = toolchain.runCommand("-aif2mnc " + stem + ".aifs", workDir.string());
            auto r3 = toolchain.runCommand("-mnc2cfg " + stem + ".mnc", workDir.string());
            consoleLog += "\n--- CFG ---\n" + r1.output + r2.output + r3.output;
        }
        ImGui::SameLine();

        if (ImGui::Button("DPN (.dpn)")) {
            saveTextFile(currentFile, editor.GetText());
            auto r1 = toolchain.runCommand("-qrz2aifs " + qrzName, workDir.string());
            auto r2 = toolchain.runCommand("-aif2mnc " + stem + ".aifs", workDir.string());
            auto r3 = toolchain.runCommand("-mnc2dpn " + stem + ".mnc", workDir.string());
            consoleLog += "\n--- DPN ---\n" + r1.output + r2.output + r3.output;
        }

        ImGui::Separator();

        float availH = ImGui::GetContentRegionAvail().y;
        float editorH = availH * 0.65f;

        ImGui::BeginChild("EditorPane", ImVec2(0, editorH), true);
        editor.Render("QuartzEditor");
        ImGui::EndChild();

        ImGui::BeginChild("ConsolePane", ImVec2(0, 0), true);
        if (ImGui::SmallButton("Clear Console")) {
            consoleLog.clear();
        }
        ImGui::SameLine();
        ImGui::TextUnformatted("Averest Toolchain Output");
        ImGui::Separator();
        ImGui::TextUnformatted(consoleLog.c_str());
        ImGui::EndChild();

        ImGui::End();

        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.10f, 0.11f, 0.14f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
