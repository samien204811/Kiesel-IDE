#pragma once

#include "TextEditor.h"
#include "imgui.h"
#include "simulator/AIFSSimulator.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

class XRayProbe {
public:
    struct State {
        bool enabled = false;
        bool hasResult = false;
        bool stale = false; // editor text differs from the compiled build
        bool playing = false;
        int scrubFrame = -1; // -1 = latest
        double nextStep = 0.0;
        size_t builtHash = 0;
        std::filesystem::file_time_type aifsTime{};
        std::string statusText = "Idle";
        kiesel::sim::Result result;
    };

    static void triggerNow(State &st, const std::string &source, const std::filesystem::path &file) {
        st.aifsTime = {};
        update(st, source, false, file);
    }

    // Runs once per new .aifs build, so a failure is not retried every frame
    static void update(State &st, const std::string &source, bool textChanged,
                       const std::filesystem::path &file) {
        if (!st.enabled)
            return;
        if (file.extension() != ".qrz") {
            fail(st, "Open a Quartz .qrz file");
            return;
        }
        auto aifs = file;
        aifs.replace_extension(".aifs");
        std::error_code ec;
        const auto built = std::filesystem::last_write_time(aifs, ec);
        if (ec) {
            fail(st, "Compile to create " + aifs.filename().string());
            st.aifsTime = {};
            return;
        }
        if (built == st.aifsTime) {
            if (textChanged)
                st.stale = std::hash<std::string>{}(source) != st.builtHash;
            return;
        }

        st.aifsTime = built;
        const auto saved = std::filesystem::last_write_time(file, ec);
        st.stale = !ec && saved > built;
        st.builtHash = st.stale ? 0 : std::hash<std::string>{}(source);
        st.scrubFrame = -1;
        st.playing = false;
        try {
            st.result = kiesel::sim::AIFSSimulator::run(aifs, 10);
            st.hasResult = st.result.success && !st.result.trace.empty();
            st.statusText = st.hasResult
                                ? "Ready"
                                : st.result.success
                                      ? "No frames produced"
                                      : "Simulation failed: " + st.result.error;
            if (st.hasResult)
                st.statusText = aifs.filename().string() + (allDefault(st.result)
                                                                ? ": every value is 0/false"
                                                                : ": ready");
        } catch (const std::exception &e) {
            fail(st, std::string("Error: ") + e.what());
        }
    }

    // Call after editor.Render(), with the editor's window still current
    static void renderInlineAnnotations(const State &st, TextEditor &editor, ImFont *editorFont) {
        if (!st.enabled || !st.hasResult || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId))
            return;

        const auto lines = editor.GetTextLines();
        if (lines.empty())
            return;

        const int last = frameIndex(st);
        std::map<std::string, std::string> latest;
        for (int i = 0; i <= last; ++i)
            for (const auto &var: st.result.variables) {
                const auto &values = st.result.trace[i].state.values;
                const auto it = values.find(var.name);
                if (it != values.end())
                    latest[var.name] = kiesel::sim::valueToString(it->second);
            }

        struct Tag {
            std::string text;
            bool changed = false;
        };
        std::map<int, Tag> tags;
        const auto &changed = st.result.trace[last].changedVariables;
        for (const auto &[name, value]: latest) {
            const int line = findLine(lines, name);
            if (line < 0)
                continue;
            Tag &tag = tags[line];
            tag.text += (tag.text.empty() ? "" : "   ") + name + " = " + value;
            tag.changed |= std::find(changed.begin(), changed.end(), name) != changed.end();
        }

        // Measure with the editor's font, or rows drift away from their lines
        if (editorFont)
            ImGui::PushFont(editorFont);
        const float lineH = ImGui::GetTextLineHeight();
        const ImVec2 min = ImGui::GetWindowPos();
        const ImVec2 max(min.x + ImGui::GetWindowWidth(), min.y + ImGui::GetWindowHeight());
        const int cursorLine = editor.GetCursorPosition().mLine;
        const float cursorY = editor.GetCursorScreenPosition().y;

        ImDrawList *draw = ImGui::GetForegroundDrawList();
        draw->PushClipRect(min, max, true);
        for (const auto &[line, tag]: tags) {
            const float y = cursorY + (line - cursorLine) * lineH;
            if (y < min.y || y + lineH > max.y)
                continue;
            const std::string label = "// " + tag.text;
            const ImVec2 size = ImGui::CalcTextSize(label.c_str());
            const float x = max.x - size.x - 30.0f;
            const int alpha = st.stale ? 110 : 255;
            draw->AddRectFilled(ImVec2(x - 10, y), ImVec2(x + size.x + 10, y + lineH),
                                tag.changed ? IM_COL32(52, 88, 200, alpha) : IM_COL32(18, 32, 82, alpha), 4.0f);
            draw->AddRectFilled(ImVec2(x - 10, y), ImVec2(x - 7, y + lineH),
                                IM_COL32(120, 165, 255, alpha), 2.0f);
            draw->AddText(ImVec2(x, y), IM_COL32(220, 232, 255, alpha), label.c_str());
        }
        draw->PopClipRect();
        if (editorFont)
            ImGui::PopFont();
    }

    static void renderInspector(State &st) {
        if (!st.enabled || !st.hasResult)
            return;

        const int maxFrame = static_cast<int>(st.result.trace.size()) - 1;
        if (st.playing && ImGui::GetTime() >= st.nextStep) {
            st.scrubFrame = frameIndex(st) + 1;
            st.nextStep = ImGui::GetTime() + 0.2;
            st.playing = st.scrubFrame < maxFrame;
        }

        if (ImGui::Button(st.playing ? "Pause" : "Play", ImVec2(64, 0))) {
            st.playing = !st.playing;
            if (st.playing && frameIndex(st) == maxFrame)
                st.scrubFrame = 0;
        }
        ImGui::SameLine();
        int frame = frameIndex(st);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderInt("##scrub", &frame, 0, maxFrame, "Frame %d")) {
            st.scrubFrame = frame;
            st.playing = false;
        }

        const auto &current = st.result.trace[frameIndex(st)];
        if (ImGui::BeginTable("XRayVariables", 4,
                              ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY,
                              ImVec2(0, current.transitionGuards.empty() ? 0.0f : -22.0f))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            for (const char *title: {"Variable", "Value", "Type", "Section"})
                ImGui::TableSetupColumn(title);
            ImGui::TableHeadersRow();
            for (const auto &var: st.result.variables) {
                const auto it = current.state.values.find(var.name);
                if (it == current.state.values.end())
                    continue;
                const auto &c = current.changedVariables;
                ImGui::TableNextRow();
                if (std::find(c.begin(), c.end(), var.name) != c.end())
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, IM_COL32(65, 105, 225, 80));
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(var.name.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(kiesel::sim::valueToString(it->second).c_str());
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", var.type.c_str());
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", var.section.c_str());
            }
            ImGui::EndTable();
        }
        if (!current.transitionGuards.empty()) {
            std::string guards = "Guards:";
            for (const auto &g: current.transitionGuards)
                guards += "  " + std::string(g);
            ImGui::TextDisabled("%s", guards.c_str());
        }
    }

    static void renderWaveformStrip(const State &st, float height = 56.0f) {
        if (!st.enabled || !st.hasResult || st.result.trace.empty())
            return;

        const int steps = std::min(10, static_cast<int>(st.result.trace.size()));
        const int activeIdx = st.scrubFrame < 0
                                  ? steps - 1
                                  : std::clamp(st.scrubFrame, 0, steps - 1);

        const int lanes = std::min(3, static_cast<int>(st.result.variables.size()));
        if (lanes <= 0)
            return;

        const float availW = ImGui::GetContentRegionAvail().x;
        const float labelW = 104.0f;
        const float plotW = std::max(60.0f, availW - labelW - 18.0f);

        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(12, 18, 34, 235));
        ImGui::BeginChild("##XRayWaveformStrip",
                          ImVec2(0.0f, height),
                          false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 base = ImGui::GetWindowPos();
        dl->AddLine(base, ImVec2(base.x + availW, base.y), IM_COL32(92, 148, 255, 85), 1.0f);

        const float laneH = (height - 8.0f) / static_cast<float>(lanes);
        const float stepW = plotW / static_cast<float>(steps);
        const ImVec2 plotOrigin(base.x + labelW, base.y + 4.0f);

        ImGui::InvisibleButton("##WaveformClickArea", ImVec2(availW, height));
        const bool hovered = ImGui::IsItemHovered();
        const ImVec2 mouse = ImGui::GetIO().MousePos;

        for (int l = 0; l < lanes; ++l) {
            const auto &var = st.result.variables[static_cast<size_t>(l)];
            const float ly0 = plotOrigin.y + static_cast<float>(l) * laneH;
            const float ly1 = ly0 + laneH - 3.0f;
            const float hiY = ly0 + 4.0f;
            const float loY = ly1 - 3.0f;

            dl->AddText(ImVec2(base.x + 12.0f, (ly0 + ly1) * 0.5f - ImGui::GetTextLineHeight() * 0.5f),
                        IM_COL32(155, 185, 230, 210),
                        var.name.c_str());

            // Subtle horizontal guide
            dl->AddLine(ImVec2(plotOrigin.x, ly1),
                        ImVec2(plotOrigin.x + plotW, ly1),
                        IM_COL32(75, 105, 160, 45),
                        1.0f);

            for (int t = 0; t < steps; ++t) {
                const auto &frame = st.result.trace[static_cast<size_t>(t)];
                const auto it = frame.state.values.find(var.name);
                const std::string valStr = (it != frame.state.values.end())
                                               ? kiesel::sim::valueToString(it->second)
                                               : "0";
                const bool high = (valStr == "true" || valStr == "1"
                                   || (valStr != "0" && valStr != "false" && !valStr.empty()));
                const float y = high ? hiY : loY;
                const float x0 = plotOrigin.x + static_cast<float>(t) * stepW;
                const float x1 = x0 + stepW;

                const bool changed = std::find(frame.changedVariables.begin(),
                                               frame.changedVariables.end(),
                                               var.name) != frame.changedVariables.end();
                const ImU32 stroke = changed
                                         ? IM_COL32(125, 215, 255, 255)
                                         : IM_COL32(78, 138, 255, 215);

                dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), stroke, 2.0f);

                if (t + 1 < steps) {
                    const auto &nextFrame = st.result.trace[static_cast<size_t>(t + 1)];
                    const auto nit = nextFrame.state.values.find(var.name);
                    const std::string nextStr = (nit != nextFrame.state.values.end())
                                                    ? kiesel::sim::valueToString(nit->second)
                                                    : "0";
                    const bool nextHigh = (nextStr == "true" || nextStr == "1"
                                           || (nextStr != "0" && nextStr != "false" && !nextStr.empty()));
                    const float ny = nextHigh ? hiY : loY;
                    if (ny != y)
                        dl->AddLine(ImVec2(x1, y), ImVec2(x1, ny), stroke, 2.0f);
                }
            }
        }

        // Playhead + click-to-scrub
        const float px = plotOrigin.x + (static_cast<float>(activeIdx) + 0.5f) * stepW;
        dl->AddLine(ImVec2(px, base.y), ImVec2(px, base.y + height),
                    IM_COL32(180, 228, 255, 230), 1.75f);

        if (hovered && mouse.x >= plotOrigin.x && mouse.x <= plotOrigin.x + plotW) {
            const int clickedStep = std::clamp(
                static_cast<int>((mouse.x - plotOrigin.x) / stepW), 0, steps - 1);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                const_cast<State &>(st).scrubFrame = clickedStep;
            }
            ImGui::SetTooltip("Jump to step t=%d / %d", clickedStep + 1, steps);
        }

        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

private:
    static void fail(State &st, const std::string &message) {
        st.hasResult = false;
        st.playing = false;
        st.statusText = message;
    }

    static bool allDefault(const kiesel::sim::Result &result) {
        for (const auto &frame: result.trace)
            for (const auto &var: result.variables) {
                const auto it = frame.state.values.find(var.name);
                if (it == frame.state.values.end())
                    continue;
                const std::string v = kiesel::sim::valueToString(it->second);
                if (v != "0" && v != "false")
                    return false;
            }
        return true;
    }

    static int frameIndex(const State &st) {
        const int max = static_cast<int>(st.result.trace.size()) - 1;
        return st.scrubFrame < 0 ? max : std::clamp(st.scrubFrame, 0, max);
    }

    static bool isWord(char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    }

    // Whole-word match outside // comments; prefers a line that assigns or declares
    static int findLine(const std::vector<std::string> &lines, const std::string &name) {
        int first = -1;
        for (int r = 0; r < static_cast<int>(lines.size()); ++r) {
            const std::string code = lines[r].substr(0, lines[r].find("//"));
            for (size_t p = code.find(name); p != std::string::npos; p = code.find(name, p + 1)) {
                const size_t end = p + name.size();
                if ((p > 0 && isWord(code[p - 1])) || (end < code.size() && isWord(code[end])))
                    continue;
                if (first < 0)
                    first = r;
                const size_t next = code.find_first_not_of(" \t", end);
                if (next != std::string::npos && (code[next] == ':' ||
                                                  (code[next] == '=' && (
                                                       next + 1 >= code.size() || code[next + 1] != '='))))
                    return r;
            }
        }
        return first;
    }
};
