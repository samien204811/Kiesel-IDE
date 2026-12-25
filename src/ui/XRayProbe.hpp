#pragma once

#include "TextEditor.h"
#include "imgui.h"
#include "simulator/AIFSSimulator.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

class XRayProbe {
public:
    struct State {
        bool enabled = false;
        bool hasResult = false;
        bool stale = false;
        bool playing = false;
        bool changedOnly = false;
        int scrubFrame = -1;
        double nextStep = 0.0;
        size_t builtHash = 0;
        std::filesystem::file_time_type aifsTime{};
        std::string statusText = "Idle";
        char filter[64]{};
        kiesel::sim::Result result;
    };

    static void triggerNow(State &st, const std::string &source, const std::filesystem::path &file) {
        st.aifsTime = {};
        update(st, source, false, file);
    }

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
            if (textChanged && st.builtHash != 0)
                st.stale = std::hash<std::string>{}(source) != st.builtHash;
            return;
        }

        st.aifsTime = built;
        const auto saved = std::filesystem::last_write_time(file, ec);
        const std::string diskSource = readFileOrEmpty(file);
        st.builtHash = diskSource.empty() ? 0 : std::hash<std::string>{}(diskSource);
        const size_t editorHash = std::hash<std::string>{}(source);
        st.stale = (!ec && saved > built) || (st.builtHash != 0 && editorHash != st.builtHash);
        st.scrubFrame = -1;
        st.playing = false;

        try {
            st.result = kiesel::sim::AIFSSimulator::run(aifs, 10);
            st.hasResult = st.result.success && !st.result.trace.empty();
            if (!st.hasResult) {
                st.statusText = st.result.success
                                    ? "No frames produced"
                                    : "Simulation failed: " + st.result.error;
                return;
            }
            st.statusText = aifs.filename().string() + (allDefault(st.result)
                                                            ? " · zero/false"
                                                            : " · live");
        } catch (const std::exception &e) {
            fail(st, std::string("Error: ") + e.what());
        }
    }

    static void renderInlineAnnotations(const State &st, TextEditor &editor, ImFont *editorFont) {
        if (!st.enabled || !st.hasResult || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId))
            return;

        const auto lines = editor.GetTextLines();
        if (lines.empty())
            return;

        const int last = frameIndex(st);
        const auto names = collectVarNames(st.result);
        std::map<std::string, std::string> latest;
        for (int i = 0; i <= last; ++i) {
            const auto &values = st.result.trace[static_cast<size_t>(i)].state.values;
            for (const auto &name: names) {
                const auto it = values.find(name);
                if (it != values.end())
                    latest[name] = kiesel::sim::valueToString(it->second);
            }
        }

        struct Tag {
            std::string text;
            std::string meta;
            bool changed = false;
        };
        std::map<int, Tag> tags;
        const auto &changed = st.result.trace[static_cast<size_t>(last)].changedVariables;

        for (const auto &name: names) {
            const auto lit = latest.find(name);
            if (lit == latest.end())
                continue;
            const int line = findLine(lines, name);
            if (line < 0)
                continue;
            const bool isChanged = std::find(changed.begin(), changed.end(), name) != changed.end();
            Tag &tag = tags[line];
            if (!tag.text.empty())
                tag.text += "  ";
            tag.text += name + "=" + lit->second + (isChanged ? "*" : "");
            if (!tag.meta.empty())
                tag.meta += '\n';
            tag.meta += name + " = " + lit->second;
            tag.changed |= isChanged;
        }

        if (editorFont)
            ImGui::PushFont(editorFont);
        const float lineH = ImGui::GetTextLineHeight();
        const ImVec2 min = ImGui::GetWindowPos();
        const ImVec2 max(min.x + ImGui::GetWindowWidth(), min.y + ImGui::GetWindowHeight());
        const int cursorLine = editor.GetCursorPosition().mLine;
        const float cursorY = editor.GetCursorScreenPosition().y;
        const ImVec2 mouse = ImGui::GetIO().MousePos;

        ImDrawList *draw = ImGui::GetForegroundDrawList();
        draw->PushClipRect(min, max, true);

        const int alpha = st.stale ? 120 : 245;
        for (const auto &[line, tag]: tags) {
            const float y = cursorY + static_cast<float>(line - cursorLine) * lineH;
            if (y < min.y || y + lineH > max.y)
                continue;

            const ImVec2 size = ImGui::CalcTextSize(tag.text.c_str());
            constexpr float padX = 8.0f;
            const float x0 = max.x - size.x - padX * 2.0f - 22.0f;
            const float x1 = x0 + size.x + padX * 2.0f;
            const ImVec2 r0(x0, y + 1.0f);
            const ImVec2 r1(x1, y + lineH - 1.0f);

            const ImU32 bg = st.stale
                                 ? IM_COL32(52, 42, 24, alpha)
                                 : (tag.changed ? IM_COL32(38, 66, 128, alpha) : IM_COL32(28, 32, 38, alpha));
            const ImU32 accent = st.stale
                                     ? IM_COL32(226, 166, 68, alpha)
                                     : (tag.changed ? IM_COL32(102, 188, 255, alpha) : IM_COL32(78, 112, 178, alpha));

            draw->AddRectFilled(r0, r1, bg, 4.0f);
            draw->AddRectFilled(ImVec2(r0.x, r0.y), ImVec2(r0.x + 3.0f, r1.y), accent, 2.0f);
            draw->AddText(ImVec2(r0.x + padX, y + (lineH - size.y) * 0.5f),
                          IM_COL32(224, 232, 246, alpha), tag.text.c_str());

            if (mouse.x >= r0.x && mouse.x <= r1.x && mouse.y >= r0.y && mouse.y <= r1.y) {
                ImGui::SetTooltip("%s%s", tag.meta.c_str(),
                                  st.stale ? "\n(stale: recompile .qrz)" : "");
            }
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

        const int curIdx = frameIndex(st);

        if (ImGui::Button(st.playing ? "Pause" : "Play", ImVec2(58, 0))) {
            st.playing = !st.playing;
            if (st.playing && curIdx == maxFrame)
                st.scrubFrame = 0;
        }
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::Button("<") && curIdx > 0) {
            st.playing = false;
            st.scrubFrame = curIdx - 1;
        }
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::Button(">") && curIdx < maxFrame) {
            st.playing = false;
            st.scrubFrame = curIdx + 1;
        }
        ImGui::SameLine(0.0f, 6.0f);

        int frame = curIdx;
        ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - 118.0f));
        if (ImGui::SliderInt("##scrub", &frame, 0, maxFrame, "t=%d")) {
            st.scrubFrame = frame;
            st.playing = false;
        }
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::SmallButton("Latest")) {
            st.playing = false;
            st.scrubFrame = -1;
        }

        ImGui::SetNextItemWidth(160.0f);
        ImGui::InputTextWithHint("##xrayFilter", "Filter vars...", st.filter, sizeof(st.filter));
        ImGui::SameLine(0.0f, 8.0f);
        ImGui::Checkbox("Changed only", &st.changedOnly);

        const std::string needle = toLower(st.filter);
        const auto &current = st.result.trace[static_cast<size_t>(curIdx)];
        const auto names = collectVarNames(st.result);

        if (ImGui::BeginTable("XRayVariables", 2,
                              ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY,
                              ImVec2(0, current.transitionGuards.empty() ? 0.0f : -24.0f))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Variable");
            ImGui::TableSetupColumn("Value");
            ImGui::TableHeadersRow();

            for (const auto &name: names) {
                const auto it = current.state.values.find(name);
                if (it == current.state.values.end())
                    continue;
                const bool isChanged = std::find(current.changedVariables.begin(),
                                                 current.changedVariables.end(),
                                                 name) != current.changedVariables.end();
                if (st.changedOnly && !isChanged)
                    continue;
                if (!needle.empty() && toLower(name.c_str()).find(needle) == std::string::npos)
                    continue;

                ImGui::TableNextRow();
                if (isChanged)
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, IM_COL32(53, 116, 240, 72));
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(name.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(kiesel::sim::valueToString(it->second).c_str());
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

    static void renderWaveformStrip(const State &st, float height = 58.0f) {
        if (!st.enabled || !st.hasResult || st.result.trace.empty())
            return;

        const int steps = std::min(10, static_cast<int>(st.result.trace.size()));
        const int activeIdx = st.scrubFrame < 0
                                  ? steps - 1
                                  : std::clamp(st.scrubFrame, 0, steps - 1);

        const auto names = collectVarNames(st.result);
        const int lanes = std::min(3, static_cast<int>(names.size()));
        if (lanes <= 0)
            return;

        const float availW = ImGui::GetContentRegionAvail().x;
        constexpr float labelW = 108.0f;
        const float plotW = std::max(60.0f, availW - labelW - 16.0f);

        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(23, 25, 28, 252));
        ImGui::BeginChild("##XRayWaveformStrip",
                          ImVec2(0.0f, height),
                          false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 base = ImGui::GetWindowPos();
        dl->AddLine(base, ImVec2(base.x + availW, base.y), IM_COL32(54, 58, 65, 255), 1.0f);

        const float laneH = (height - 8.0f) / static_cast<float>(lanes);
        const float stepW = plotW / static_cast<float>(steps);
        const ImVec2 plotOrigin(base.x + labelW, base.y + 4.0f);

        ImGui::InvisibleButton("##WaveformClickArea", ImVec2(availW, height));
        const bool hovered = ImGui::IsItemHovered();
        const bool activeDrag = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
        const ImVec2 mouse = ImGui::GetIO().MousePos;

        for (int l = 0; l < lanes; ++l) {
            const std::string &name = names[static_cast<size_t>(l)];
            const float ly0 = plotOrigin.y + static_cast<float>(l) * laneH;
            const float ly1 = ly0 + laneH - 3.0f;
            const float hiY = ly0 + 4.0f;
            const float loY = ly1 - 3.0f;

            dl->AddText(ImVec2(base.x + 10.0f, (ly0 + ly1) * 0.5f - ImGui::GetTextLineHeight() * 0.5f),
                        IM_COL32(158, 168, 184, 220),
                        name.c_str());

            dl->AddLine(ImVec2(plotOrigin.x, ly1),
                        ImVec2(plotOrigin.x + plotW, ly1),
                        IM_COL32(54, 58, 65, 160),
                        1.0f);

            for (int t = 0; t < steps; ++t) {
                const auto &frame = st.result.trace[static_cast<size_t>(t)];
                const auto it = frame.state.values.find(name);
                const std::string valStr = (it != frame.state.values.end())
                                               ? kiesel::sim::valueToString(it->second)
                                               : "0";
                const float norm = sampleNorm(valStr);
                const float y = loY - norm * (loY - hiY);
                const float x0 = plotOrigin.x + static_cast<float>(t) * stepW;
                const float x1 = x0 + stepW;

                const bool changed = std::find(frame.changedVariables.begin(),
                                               frame.changedVariables.end(),
                                               name) != frame.changedVariables.end();
                const ImU32 stroke = changed
                                         ? IM_COL32(112, 214, 255, 255)
                                         : IM_COL32(78, 138, 255, 200);

                dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), stroke, 2.0f);

                if (t + 1 < steps) {
                    const auto &[step, state, changedVariables, transitionGuards] = st.result.trace[static_cast<size_t>(t + 1)];
                    const auto nit = state.values.find(name);
                    const std::string nextStr = (nit != state.values.end())
                                                    ? kiesel::sim::valueToString(nit->second)
                                                    : "0";
                    const float ny = loY - sampleNorm(nextStr) * (loY - hiY);
                    if (std::fabs(ny - y) > 0.5f)
                        dl->AddLine(ImVec2(x1, y), ImVec2(x1, ny), stroke, 2.0f);
                }
            }
        }

        const float px = plotOrigin.x + (static_cast<float>(activeIdx) + 0.5f) * stepW;
        dl->AddLine(ImVec2(px, base.y), ImVec2(px, base.y + height),
                    IM_COL32(142, 210, 255, 235), 1.75f);

        if ((hovered || activeDrag) && mouse.x >= plotOrigin.x && mouse.x <= plotOrigin.x + plotW) {
            const int step = std::clamp(
                static_cast<int>((mouse.x - plotOrigin.x) / stepW), 0, steps - 1);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || activeDrag) {
                auto &mut = const_cast<State &>(st);
                mut.playing = false;
                mut.scrubFrame = step;
            }
            const float hx = plotOrigin.x + (static_cast<float>(step) + 0.5f) * stepW;
            dl->AddLine(ImVec2(hx, base.y), ImVec2(hx, base.y + height),
                        IM_COL32(255, 255, 255, 70), 1.0f);
            ImGui::SetTooltip("Scrub to t=%d / %d", step + 1, steps);
        }

        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

private:
    static std::vector<std::string> collectVarNames(const kiesel::sim::Result &result) {
        std::set<std::string> seen;
        for (const auto &frame: result.trace) {
            for (const auto &[k, _]: frame.state.values)
                seen.insert(k);
        }
        return std::vector<std::string>(seen.begin(), seen.end());
    }

    static void fail(State &st, const std::string &message) {
        st.hasResult = false;
        st.playing = false;
        st.statusText = message;
    }

    static std::string readFileOrEmpty(const std::filesystem::path &path) {
        std::ifstream ifs(path, std::ios::binary);
        if (!ifs)
            return {};
        std::ostringstream ss;
        ss << ifs.rdbuf();
        return ss.str();
    }

    static std::string toLower(const char *s) {
        std::string out(s ? s : "");
        for (char &c: out)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return out;
    }

    static float sampleNorm(const std::string &val) {
        if (val == "true" || val == "1") return 1.0f;
        if (val == "false" || val == "0" || val.empty()) return 0.0f;
        char *end = nullptr;
        const double num = std::strtod(val.c_str(), &end);
        if (end != val.c_str() && *end == '\0')
            return std::clamp(static_cast<float>(std::fabs(num) > 0.0 ? 1.0 : 0.0), 0.0f, 1.0f);
        return 0.65f;
    }

    static bool allDefault(const kiesel::sim::Result &result) {
        for (const auto &frame: result.trace) {
            for (const auto &[_, val]: frame.state.values) {
                const std::string v = kiesel::sim::valueToString(val);
                if (v != "0" && v != "false")
                    return false;
            }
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

    static size_t findCommentStart(const std::string &line) {
        bool inStr = false;
        for (size_t i = 0; i + 1 < line.size(); ++i) {
            if (line[i] == '"' && (i == 0 || line[i - 1] != '\\'))
                inStr = !inStr;
            if (!inStr && line[i] == '/' && line[i + 1] == '/')
                return i;
        }
        return std::string::npos;
    }

    static int findLine(const std::vector<std::string> &lines, const std::string &name) {
        int first = -1;
        for (int r = 0; r < static_cast<int>(lines.size()); ++r) {
            const size_t cpos = findCommentStart(lines[r]);
            const std::string code = cpos == std::string::npos ? lines[r] : lines[r].substr(0, cpos);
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
