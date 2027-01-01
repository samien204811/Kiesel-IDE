#pragma once

#include "AppState.hpp"
#include "ai/QuartzAIAssistant.hpp"
#include "ai/OllamaClient.hpp"
#include "ProblemsPanel.hpp"
#include "TerminalPanel.hpp"
#include "imgui.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <thread>
#include <string>
#include <string_view>
#include <vector>
#include "MqrzDevicePanel.hpp"
#include "QuartzAIPanel.hpp"

class ConsolePanel {
public:
    static void render(AppState &state, GLFWwindow *window, const std::string &editorText,
                       const std::string &selectedText) {
        pushTheme();
        MqrzDevicePanel::tick();
        ImGui::BeginChild("ConsolePane", ImVec2(0, 0), false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        renderTabBar(state);

        // A tab change (clicked or set by the app) restarts the drift-in
        static Tab shown = state.activeBottomTab;
        static float progress = 1.0f, direction = 1.0f;
        if (shown != state.activeBottomTab) {
            direction = tabIndex(state.activeBottomTab) > tabIndex(shown) ? 1.0f : -1.0f;
            shown = state.activeBottomTab;
            progress = 0.0f;
        }
        progress = std::min(1.0f, progress + step() / 0.32f);
        const float rest = (1.0f - progress) * (1.0f - progress) * (1.0f - progress); // ease-out

        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + direction * 36.0f * rest);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (1.0f - rest));
        beginCard("##Content", ImVec2(0, 0), mix(windowBg(), accent(), 0.02f));
        switch (state.activeBottomTab) {
            case Tab::Problems: ProblemsPanel::render(state);
                break;
            case Tab::Output: renderOutput(state, window);
                break;
            case Tab::DebugConsole: renderValidation(state, window);
                break;
            case Tab::Terminal: TerminalPanel::render();
                break;
            case Tab::Simulation: renderSimulation(state);
                break;
            case Tab::Microcontroller:
                MqrzDevicePanel::render();
                break;
            case Tab::QuartzAI:
                QuartzAIPanel::render(state, editorText, selectedText);
                break;
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();

        ImGui::EndChild();
        popTheme();
    }

    static void shutdown() {
        kiesel::ai::QuartzAIAssistant::shutdown();

        auto &discovery = modelDiscoveryState();
        if (discovery.worker.joinable()) {
            discovery.worker.join();
        }
    }

private:
    using Tab = AppState::BottomPanelTab;
    static constexpr int kColors = 15;

    // ---------------- Palette ----------------
    static ImVec4 accent() { return {0.26f, 0.59f, 0.98f, 1.0f}; }
    static ImVec4 positive() { return {0.30f, 0.74f, 0.55f, 1.0f}; }
    static ImVec4 caution() { return {0.93f, 0.68f, 0.30f, 1.0f}; }
    static ImVec4 danger() { return {0.93f, 0.38f, 0.40f, 1.0f}; }

    static ImVec4 alpha(ImVec4 c, float a) {
        c.w = a;
        return c;
    }

    static ImVec4 windowBg() { return ImGui::GetStyleColorVec4(ImGuiCol_WindowBg); }
    static ImVec4 text(float a = 1.0f) { return alpha(ImGui::GetStyleColorVec4(ImGuiCol_Text), a); }

    static ImVec4 mix(ImVec4 a, ImVec4 b, float t) {
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w};
    }

    static ImU32 u32(ImVec4 c) { return ImGui::GetColorU32(c); }

    static void pushTheme() {
        const ImVec4 well = mix(windowBg(), accent(), 0.07f);
        const struct {
            ImGuiCol id{};
            ImVec4 color;
        } colors[kColors] = {
            {ImGuiCol_Button, alpha(accent(), 0.14f)},
            {ImGuiCol_ButtonHovered, alpha(accent(), 0.26f)},
            {ImGuiCol_ButtonActive, alpha(accent(), 0.40f)},
            {ImGuiCol_Header, alpha(accent(), 0.20f)},
            {ImGuiCol_HeaderHovered, alpha(accent(), 0.12f)},
            {ImGuiCol_HeaderActive, alpha(accent(), 0.30f)},
            {ImGuiCol_FrameBg, well},
            {ImGuiCol_FrameBgHovered, alpha(accent(), 0.14f)},
            {ImGuiCol_FrameBgActive, alpha(accent(), 0.20f)},
            {ImGuiCol_CheckMark, accent()},
            {ImGuiCol_Border, alpha(accent(), 0.18f)},
            {ImGuiCol_TableHeaderBg, well},
            {ImGuiCol_TableBorderLight, alpha(accent(), 0.14f)},
            {ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0)},
            {ImGuiCol_ScrollbarGrab, alpha(accent(), 0.30f)},
        };
        for (const auto &c: colors) ImGui::PushStyleColor(c.id, c.color);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 5.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(10.0f, 6.0f));
    }

    static void popTheme() {
        ImGui::PopStyleVar(4);
        ImGui::PopStyleColor(kColors);
    }

    // ---------------- Building blocks ----------------
    // Caller must call ImGui::EndChild()
    static void beginCard(const char *id, ImVec2 size, ImVec4 bg) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, bg);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
        ImGui::BeginChild(id, size, true);
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    static void title(const char *) { ImGui::AlignTextToFramePadding(); }

    static bool action(const char *label, bool enabled = true) {
        ImGui::BeginDisabled(!enabled);
        const bool clicked = ImGui::Button(label);
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, 6.0f);
        return clicked && enabled;
    }

    static void endHeader() {
        ImGui::NewLine();
        ImGui::Separator();
        ImGui::Spacing();
    }

    static void copy(GLFWwindow *window, const std::string &s) {
        if (window) glfwSetClipboardString(window, s.c_str());
        else ImGui::SetClipboardText(s.c_str());
    }

    // ---------------- Motion ----------------
    static float step() { return std::min(ImGui::GetIO().DeltaTime, 0.05f); }
    // Frame-rate independent glide toward a target
    static float glide(float now, float target, float speed) {
        return now + (target - now) * (1.0f - std::exp(-speed * step()));
    }

    // ---------------- Top tab bar ----------------
    static constexpr int kTabs = 7;

    static int tabIndex(Tab tab) {
        constexpr Tab order[kTabs] = {
            Tab::Problems, Tab::Output, Tab::DebugConsole, Tab::Terminal,
            Tab::Simulation, Tab::Microcontroller, Tab::QuartzAI
        };
        for (int i = 0; i < kTabs; ++i)
            if (order[i] == tab) return i;
        return 0;
    }

    static void renderTabBar(AppState &state) {
        const struct {
            const char *label;
            Tab tab;
        } items[kTabs] = {
            {"Problems", Tab::Problems}, {"Output", Tab::Output},
            {"Quartz Validation", Tab::DebugConsole}, {"Terminal", Tab::Terminal},
            {"Simulation", Tab::Simulation}, {"Mqrz Devices", Tab::Microcontroller},
            {"Quartz AI", Tab::QuartzAI}
        };
        static float pillX = -1.0f, pillW = 0.0f, hover[kTabs] = {};

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float barW = ImGui::GetContentRegionAvail().x, barH = 42.0f;
        const auto time = static_cast<float>(ImGui::GetTime());
        ImDrawList *dl = ImGui::GetWindowDrawList();

        float x[kTabs], w[kTabs], cursor = 10.0f;
        for (int i = 0; i < kTabs; ++i) {
            x[i] = cursor;
            w[i] = ImGui::CalcTextSize(items[i].label).x + 34.0f;
            cursor += w[i] + 4.0f;
        }

        // The highlight glides and stretches between tabs
        const int active = tabIndex(state.activeBottomTab);
        if (pillX < 0.0f) {
            pillX = x[active];
            pillW = w[active];
        }
        pillX = glide(pillX, x[active], 14.0f);
        pillW = glide(pillW, w[active], 10.0f);

        const ImVec2 a(origin.x + pillX, origin.y + 6.0f), b(a.x + pillW, origin.y + barH - 6.0f);
        const float breathe = 0.5f + 0.5f * std::sin(time * 1.6f);
        for (int ring = 3; ring >= 1; --ring) // soft glow
            dl->AddRectFilled(ImVec2(a.x - ring * 2.0f, a.y - ring * 2.0f),
                              ImVec2(b.x + ring * 2.0f, b.y + ring * 2.0f),
                              u32(alpha(accent(), 0.025f + 0.015f * breathe)), 10.0f + ring * 2.0f);
        dl->AddRectFilled(a, b, u32(alpha(accent(), 0.22f)), 10.0f);
        dl->AddRectFilled(ImVec2(a.x + 12.0f, b.y - 2.0f), ImVec2(b.x - 12.0f, b.y), u32(accent()), 2.0f);

        for (int i = 0; i < kTabs; ++i) {
            ImGui::SetCursorScreenPos(ImVec2(origin.x + x[i], origin.y + 6.0f));
            if (ImGui::InvisibleButton(items[i].label, ImVec2(w[i], barH - 12.0f)))
                state.activeBottomTab = items[i].tab;
            hover[i] = glide(hover[i], ImGui::IsItemHovered() ? 1.0f : 0.0f, 12.0f);
            dl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                              u32(alpha(accent(), 0.10f * hover[i])), 10.0f);

            const ImVec2 size = ImGui::CalcTextSize(items[i].label);
            const float lift = i == active ? 0.0f : 1.5f * hover[i];
            dl->AddText(ImVec2(origin.x + x[i] + 17.0f, origin.y + (barH - size.y) * 0.5f - lift),
                        u32(text(i == active ? 1.0f : 0.55f + 0.35f * hover[i])), items[i].label);

            if (items[i].tab == Tab::DebugConsole && state.validationExecuted) {
                const ImVec4 c = state.validationSuccessful ? positive() : danger();
                const ImVec2 dot(origin.x + x[i] + w[i] - 9.0f, origin.y + barH * 0.5f);
                const float wave = std::fmod(time * 0.6f, 1.0f);
                dl->AddCircle(dot, 3.0f + 6.0f * wave, u32(alpha(c, 0.6f * (1.0f - wave))));
                dl->AddCircleFilled(dot, 3.0f, u32(c));
            }
        }

        ImGui::SetCursorScreenPos(ImVec2(origin.x + std::max(cursor, barW - 36.0f), origin.y + 7.0f));
        if (ImGui::Button("\xef\x81\xb8##HidePanel", ImVec2(28.0f, 28.0f)))
            state.showBottomPanel = false;

        // A band of light drifting along the hairline
        const float y = origin.y + barH, band = barW * 0.35f;
        const float head = origin.x - band + std::fmod(time * 0.12f, 1.0f) * (barW + band);
        const ImU32 none = u32(alpha(accent(), 0.0f)), lit = u32(alpha(accent(), 0.9f));
        dl->AddLine(ImVec2(origin.x, y), ImVec2(origin.x + barW, y), u32(alpha(accent(), 0.18f)));
        dl->AddRectFilledMultiColor(ImVec2(head, y - 1.0f), ImVec2(head + band * 0.5f, y + 1.0f), none, lit, lit, none);
        dl->AddRectFilledMultiColor(ImVec2(head + band * 0.5f, y - 1.0f), ImVec2(head + band, y + 1.0f), lit, none,
                                    none, lit);

        ImGui::SetCursorScreenPos(ImVec2(origin.x, y + 2.0f));
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
    }

    struct ModelDiscoveryState {
        std::mutex mutex;
        std::thread worker;
        bool loading = false;
        bool success = false;
        std::vector<kiesel::ai::ModelInfo> models;
        std::string error;
    };

    static ModelDiscoveryState &modelDiscoveryState() {
        static ModelDiscoveryState instance;
        return instance;
    }

    static void refreshOllamaModels() {
        auto &discovery = modelDiscoveryState();

        {
            std::lock_guard<std::mutex> lock(discovery.mutex);
            if (discovery.loading) {
                return;
            }
        }

        if (discovery.worker.joinable()) {
            discovery.worker.join();
        }

        {
            std::lock_guard<std::mutex> lock(discovery.mutex);
            discovery.loading = true;
            discovery.error.clear();
        }

        discovery.worker = std::thread([] {
            kiesel::ai::ModelsResult result;

            try {
                result = kiesel::ai::OllamaClient().listModels();
            } catch (const std::exception &e) {
                result.error = e.what();
            } catch (...) {
                result.error = "Unknown error while contacting Ollama.";
            }

            auto &state = modelDiscoveryState();
            std::lock_guard<std::mutex> lock(state.mutex);

            state.success = result.success;
            state.models = std::move(result.models);
            state.error = std::move(result.error);
            state.loading = false;
        });
    }

    static void getModelDiscoverySnapshot(
        bool &loading,
        bool &success,
        std::vector<kiesel::ai::ModelInfo> &models,
        std::string &error
    ) {
        auto &discovery = modelDiscoveryState();
        std::lock_guard<std::mutex> lock(discovery.mutex);

        loading = discovery.loading;
        success = discovery.success;
        models = discovery.models;
        error = discovery.error;
    }

    // ---------------- Quartz AI ----------------
    static void renderQuartzAI(
        const AppState &state,
        const std::string &editorText,
        const std::string &selectedText
    ) {
        using kiesel::ai::QuartzAIAssistant;
        using kiesel::ai::QuartzAISnapshot;

        static char question[4096] = {};
        static char model[128] = "qwen3.5:4b";

        const QuartzAISnapshot snapshot = QuartzAIAssistant::snapshot();

        title("Quartz AI");
        ImGui::TextDisabled(
            "Read-only assistant grounded in your local Quartz lecture material."
        );
        endHeader();

        ImGui::Text("Active file");
        ImGui::SameLine(110.0f);

        if (state.hasActiveQrz()) {
            ImGui::TextColored(
                positive(), "%s",
                state.currentFile.filename().string().c_str()
            );
        } else {
            ImGui::TextColored(caution(), "No active .qrz file");
        }

        const bool canAsk = state.hasActiveQrz() &&
                            editorText.size() > 0 &&
                            question[0] != '\0' &&
                            !snapshot.running;

        ImGui::Spacing();
        ImGui::SetNextItemWidth(220.0f);
        ImGui::InputText("Model", model, sizeof(model));

        ImGui::Spacing();
        ImGui::Text("Question");
        ImGui::InputTextMultiline(
            "##QuartzAIQuestion",
            question,
            sizeof(question),
            ImVec2(-1.0f, 76.0f)
        );

        if (action("Ask Quartz AI", canAsk)) {
            const std::string source = selectedText.empty()
                                           ? editorText
                                           : selectedText;

#ifdef KIESEL_PROJECT_ROOT
            const std::filesystem::path projectRoot = KIESEL_PROJECT_ROOT;
#else
            const std::filesystem::path projectRoot =
                    std::filesystem::current_path();
#endif

            QuartzAIAssistant::start(
                projectRoot,
                model,
                question,
                source
            );
        }

        if (snapshot.running) {
            if (action("Cancel request")) {
                QuartzAIAssistant::cancel();
            }
            ImGui::SameLine();
            ImGui::TextColored(caution(), "%s", snapshot.status.c_str());
        } else if (!snapshot.status.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", snapshot.status.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextDisabled(
            "%s",
            selectedText.empty()
                ? "Context: full editor buffer"
                : "Context: selected Quartz code"
        );

        beginCard(
            "##QuartzAIAnswer",
            ImVec2(0, 0),
            mix(windowBg(), accent(), 0.04f)
        );

        if (!snapshot.answer.empty()) {
            ImGui::TextWrapped("%s", snapshot.answer.c_str());
        } else if (snapshot.running) {
            ImGui::TextDisabled("Waiting for the assistant response...");
        } else {
            ImGui::TextDisabled(
                "Ask a question about Quartz syntax, semantics, "
                "lecture material, or the active source code."
            );
        }

        if (!snapshot.error.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(danger(), "Error");
            ImGui::TextWrapped("%s", snapshot.error.c_str());
        }

        if (!snapshot.passages.empty()) {
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Text("Retrieved lecture sources");

            for (std::size_t i = 0; i < snapshot.passages.size(); ++i) {
                const auto &passage = snapshot.passages[i];

                ImGui::BulletText(
                    "%s — page%s %d%s",
                    passage.source.c_str(),
                    passage.pageStart == passage.pageEnd ? "" : "s",
                    passage.pageStart,
                    passage.pageStart == passage.pageEnd
                        ? ""
                        : ("-" + std::to_string(passage.pageEnd)).c_str()
                );

                ImGui::PushID(static_cast<int>(i));
                if (ImGui::TreeNode("Passage")) {
                    ImGui::TextWrapped("%s", passage.content.c_str());
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
        }

        ImGui::EndChild();
    }

    // ---------------- Output ----------------
    static ImVec4 lineColor(std::string_view line) {
        const auto has = [line](std::string_view s) { return line.find(s) != std::string_view::npos; };
        if (has("error") || has("Error") || has("ERROR") || has("failed") || has("Failed") || has("FAILED"))
            return danger();
        if (has("warning") || has("Warning") || has("WARNING")) return caution();
        if (has("success") || has("Success") || has("completed")) return positive();
        if (has("info") || has("Info")) return accent();
        return text(0.86f);
    }

    static void renderOutput(AppState &state, GLFWwindow *window) {
        static bool follow = true;
        static char query[256] = {};
        static std::string previous;

        std::vector<std::string_view> lines;
        std::string filtered;
        const std::string_view log(state.activityLog), filter(query);
        for (std::size_t pos = 0; pos < log.size();) {
            std::size_t end = log.find('\n', pos);
            if (end == std::string_view::npos) end = log.size();
            const std::string_view line = log.substr(pos, end - pos);
            if (line.find(filter) != std::string_view::npos) {
                lines.push_back(line);
                filtered.append(line).push_back('\n');
            }
            pos = end + 1;
        }

        title("Output");
        ImGui::SetNextItemWidth(220.0f);
        ImGui::InputTextWithHint("##Filter", "Filter output...", query, sizeof(query));
        ImGui::SameLine();
        if (action("Reset", query[0] != '\0')) query[0] = '\0';
        ImGui::Checkbox("Follow", &follow);
        ImGui::SameLine(0.0f, 16.0f);
        if (action("Copy shown", !filtered.empty())) copy(window, filtered);
        if (action("Copy all", !state.activityLog.empty())) copy(window, state.activityLog);
        const bool clear = action("Clear log");
        endHeader();

        beginCard("##Log", ImVec2(0, 0), mix(windowBg(), accent(), 0.05f));
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(lines.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                ImGui::PushStyleColor(ImGuiCol_Text, lineColor(lines[i]));
                ImGui::TextUnformatted(lines[i].data(), lines[i].data() + lines[i].size());
                ImGui::PopStyleColor();
            }
        }
        if (follow && filter.empty() && state.activityLog != previous)
            ImGui::SetScrollHereY(1.0f);
        previous = state.activityLog;
        ImGui::EndChild();

        if (clear) state.clearActivity(); // after drawing: lines point into the log
    }

    // ---------------- Quartz validation ----------------
    static void renderValidation(const AppState &state, GLFWwindow *window) {
        title("Quartz Validation");
        if (!state.validationExecuted) {
            endHeader();
            ImGui::TextWrapped("No validation run yet. Open a .qrz file and click Debug in the "
                "toolbar to check syntax and semantics.");
            return;
        }

        const bool ok = state.validationSuccessful;
        ImGui::TextColored(ok ? positive() : danger(), ok ? "Passed" : "Failed");
        ImGui::SameLine(0.0f, 10.0f);
        ImGui::TextDisabled("%s", state.validatedFile.filename().string().c_str());
        ImGui::SameLine(0.0f, 16.0f);

        static double copiedUntil = 0.0;
        const bool copied = ImGui::GetTime() < copiedUntil;
        if (action(copied ? "Copied###out" : "Copy output###out")) {
            copy(window, state.validationOutput);
            copiedUntil = ImGui::GetTime() + 1.2;
        }
        if (action("Copy report")) {
            copy(window, "File: " + state.validatedFile.string() + "\nStatus: " +
                         (ok ? "PASSED" : "FAILED") + "\n\n" + state.validationOutput);
            copiedUntil = ImGui::GetTime() + 1.2;
        }
        endHeader();

        // Left: results. Right: raw output. Stacked when narrow.
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const bool wide = avail.x >= 640.0f;
        beginCard("##Results", ImVec2(wide ? avail.x * 0.45f : 0.0f, wide ? 0.0f : avail.y * 0.5f),
                  windowBg());
        for (const auto &check: state.validationChecks) {
            ImGui::TextColored(check.passed ? positive() : danger(), check.passed ? "Pass" : "Fail");
            ImGui::SameLine(60.0f);
            ImGui::TextUnformatted(check.name.c_str());
        }
        ImGui::Spacing();
        for (const auto &d: state.validationDiagnostics) {
            const bool warn = d.severity == ValidationDiagnostic::Severity::Warning;
            const bool info = d.severity == ValidationDiagnostic::Severity::Info;
            ImGui::TextColored(info ? accent() : warn ? caution() : danger(), "%s  line %d, col %d",
                               info ? "Info" : warn ? "Warning" : "Error", d.line, d.column);
            ImGui::TextWrapped("%s", d.message.c_str());
            ImGui::Spacing();
        }
        ImGui::EndChild();
        if (wide) ImGui::SameLine();

        static std::string buffer, synced;
        if (buffer.empty() || synced != state.validationOutput) {
            synced = state.validationOutput;
            buffer = synced.empty() ? std::string("(no output)") : synced;
        }
        ImGui::InputTextMultiline("##Raw", buffer.data(), buffer.size() + 1, ImVec2(-1.0f, -1.0f),
                                  ImGuiInputTextFlags_ReadOnly);
    }

    // ---------------- Simulation ----------------
    static void renderTimeline(AppState &state, const kiesel::sim::Result &result) {
        const int count = static_cast<int>(result.trace.size());
        const float width = std::max(ImGui::GetContentRegionAvail().x, 60.0f), height = 40.0f;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##Timeline", ImVec2(width, height));

        const float cell = width / count;
        const int hover = std::clamp(static_cast<int>((ImGui::GetIO().MousePos.x - p.x) / cell), 0, count - 1);
        if (ImGui::IsItemActive()) state.currentFrame = static_cast<std::size_t>(hover);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Frame %d (%d changed)", hover,
                              static_cast<int>(result.trace[hover].changedVariables.size()));

        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, ImVec2(p.x + width, p.y + height), u32(alpha(accent(), 0.08f)), 8.0f);
        const float gap = std::min(2.0f, cell * 0.2f);
        for (int i = 0; i < count; ++i) {
            const auto changed = result.trace[i].changedVariables.size();
            const float bar = (height - 10.0f) * std::clamp(changed / 4.0f, 0.14f, 1.0f);
            const bool current = static_cast<std::size_t>(i) == state.currentFrame;
            const float x = p.x + i * cell;
            dl->AddRectFilled(ImVec2(x + gap, p.y + height - 5.0f - bar),
                              ImVec2(x + cell - gap, p.y + height - 5.0f),
                              u32(alpha(accent(), current ? 1.0f : 0.45f)), 2.0f);
        }
        static float head = 0.0f; // offset of the playhead
        head = glide(head, state.currentFrame * cell, 18.0f);
        head = std::min(head, width - cell);
        dl->AddRectFilled(ImVec2(p.x + head, p.y), ImVec2(p.x + head + cell, p.y + height),
                          u32(alpha(accent(), 0.28f)), 3.0f);
    }

    static void renderSimulation(AppState &state) {
        title("Simulation");
        if (!state.hasSimulation() || state.simulation->trace.empty()) {
            endHeader();
            ImGui::TextDisabled("No simulation frames to show. Press Simulate or F5.");
            return;
        }
        const auto &result = *state.simulation;
        const std::size_t last = result.trace.size() - 1;
        state.currentFrame = std::min(state.currentFrame, last);

        if (action("\xef\x81\x89##first")) state.firstFrame();
        if (action("\xef\x81\x88##prev")) state.previousFrame();
        if (action("\xef\x81\x91##next")) state.nextFrame();
        if (action("\xef\x81\x90##last")) state.lastFrame();
        ImGui::Text("Frame %zu of %zu", state.currentFrame, last);
        ImGui::SameLine(0.0f, 16.0f);
        static bool changedOnly = false;
        ImGui::Checkbox("Changed only", &changedOnly);
        ImGui::SameLine();
        endHeader();

        renderTimeline(state, result);
        ImGui::Spacing();

        const auto &frame = result.trace[state.currentFrame];
        if (!ImGui::BeginTable("Variables", 3,
                               ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_Resizable |
                               ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY))
            return;
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Variable");
        ImGui::TableSetupColumn("Previous");
        ImGui::TableSetupColumn("Current");
        ImGui::TableHeadersRow();

        for (const auto &variable: result.variables) {
            const auto current = frame.state.values.find(variable.name);
            if (current == frame.state.values.end()) continue;
            const bool changed = std::find(frame.changedVariables.begin(), frame.changedVariables.end(),
                                           variable.name) != frame.changedVariables.end();
            if (changedOnly && !changed) continue;

            std::string before = "\xe2\x80\x94";
            if (state.currentFrame > 0) {
                const auto &values = result.trace[state.currentFrame - 1].state.values;
                const auto it = values.find(variable.name);
                if (it != values.end()) before = kiesel::sim::valueToString(it->second);
            }
            const std::string now = kiesel::sim::valueToString(current->second);

            ImGui::TableNextRow();
            if (changed) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, u32(alpha(accent(), 0.16f)));
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(variable.name.c_str());
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", before.c_str());
            ImGui::TableNextColumn();
            ImGui::TextColored(changed ? accent() : text(), "%s", now.c_str());
        }
        ImGui::EndTable();
    }
};
