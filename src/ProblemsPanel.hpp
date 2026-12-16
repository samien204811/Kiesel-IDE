#pragma once

#include "AppState.hpp"
#include "imgui.h"
#include "imgui_internal.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

class ProblemsPanel
{
public:
    static void render(AppState &state)
    {
        ImGui::Text("PROBLEMS");
        ImGui::Separator();

        const auto &all = collectProblems(state.consoleLog);

        const ImVec4 errorColor(0.90f, 0.42f, 0.42f, 1.0f);
        const ImVec4 warningColor(0.90f, 0.60f, 0.30f, 1.0f);

        std::size_t errors = 0;
        std::size_t warnings = 0;

        for (const auto &p : all) {
            if (p.severity == Severity::Error)
                ++errors;
            else
                ++warnings;
        }

        static bool showErrors = true;
        static bool showWarnings = true;
        static int selected = -1;

        // Summary
        ImGui::TextColored(errorColor, "%zu error%s", errors, errors == 1 ? "" : "s");

        ImGui::SameLine(0.0f, 14.0f);

        ImGui::TextColored(warningColor, "%zu warning%s", warnings, warnings == 1 ? "" : "s");

        ImGui::SameLine(0.0f, 24.0f);

        ImGui::Checkbox("Errors", &showErrors);
        ImGui::SameLine();
        ImGui::Checkbox("Warnings", &showWarnings);

        ImGui::Spacing();
        ImGui::Separator();

        if (all.empty()) {
            ImGui::Spacing();
            ImGui::TextDisabled("No problems found.");
            ImGui::TextDisabled("Compiler diagnostics and simulation errors will appear here.");
            return;
        }

        // Apply filters
        std::vector<int> visible;

        for (std::size_t i = 0; i < all.size(); ++i) {
            const bool isError = all[i].severity == Severity::Error;

            if ((isError && showErrors) || (!isError && showWarnings)) {
                visible.push_back(static_cast<int>(i));
            }
        }

        if (visible.empty()) {
            ImGui::TextDisabled("All problems are hidden by the filters.");
            return;
        }

        // Problems table
        if (ImGui::BeginTable("ProblemsTable",
                              3,
                              ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH
                                  | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
                              ImVec2(0.0f, 0.0f))) {
            ImGui::TableSetupColumn("##severity", ImGuiTableColumnFlags_WidthFixed, 24.0f);

            ImGui::TableSetupColumn("Message", ImGuiTableColumnFlags_WidthStretch);

            ImGui::TableSetupColumn("Location", ImGuiTableColumnFlags_WidthFixed, 200.0f);

            ImGui::TableHeadersRow();

            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(visible.size()));

            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    const int id = visible[static_cast<std::size_t>(row)];

                    const Problem &p = all[static_cast<std::size_t>(id)];

                    const ImVec4 color = p.severity == Severity::Error ? errorColor : warningColor;

                    ImGui::PushID(id);

                    ImGui::TableNextRow();

                    // Severity indicator
                    ImGui::TableNextColumn();

                    const ImVec2 pos = ImGui::GetCursorScreenPos();

                    ImGui::GetWindowDrawList()
                        ->AddCircleFilled(ImVec2(pos.x + 7.0f,
                                                 pos.y + ImGui::GetTextLineHeight() * 0.5f),
                                          4.0f,
                                          ImGui::ColorConvertFloat4ToU32(color),
                                          12);

                    // Message
                    ImGui::TableNextColumn();

                    if (ImGui::Selectable(p.message.c_str(),
                                          selected == id,
                                          ImGuiSelectableFlags_SpanAllColumns
                                              | ImGuiSelectableFlags_AllowDoubleClick)) {
                        selected = id;

                        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                            ImGui::SetClipboardText(locationText(p, true).c_str());
                        }
                    }

                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s\nConsole line: %zu\n"
                                          "Double-click to copy location",
                                          p.message.c_str(),
                                          p.logLine + 1);
                    }

                    // Location
                    ImGui::TableNextColumn();

                    ImGui::TextDisabled("%s", locationText(p, false).c_str());

                    ImGui::PopID();
                }
            }

            ImGui::EndTable();
        }
    }

private:
    enum class Severity { Error, Warning };

    struct Problem
    {
        Severity severity = Severity::Error;

        std::string file;
        int line = 0;
        int column = 0;

        std::string message;
        std::size_t logLine = 0;
        bool hasLocation = false;
    };
    // ----------------------------------------------------
    // PROBLEMS: parsing helpers
    // ----------------------------------------------------

    static std::string lowered(std::string s)
    {
        for (char &c : s)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

        return s;
    }

    static std::string trimmed(const std::string &s)
    {
        const auto a = s.find_first_not_of(" \t\r\n");

        if (a == std::string::npos)
            return {};

        return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
    }

    static std::string stripAnsi(const std::string &s)
    {
        std::string out;

        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '\x1b' && i + 1 < s.size() && s[i + 1] == '[') {
                i += 2;

                while (i < s.size() && !(s[i] >= '@' && s[i] <= '~'))
                    ++i;

                continue;
            }

            out += s[i];
        }

        return out;
    }

    // Parse: src/main.cpp:12:5
    static void parseGnuLocation(std::string loc, Problem &p)
    {
        auto peel = [&loc](int &value) {
            const auto pos = loc.rfind(':');

            if (pos == std::string::npos || pos + 1 >= loc.size())
                return false;

            for (std::size_t i = pos + 1; i < loc.size(); ++i) {
                if (!std::isdigit(static_cast<unsigned char>(loc[i])))
                    return false;
            }

            value = std::atoi(loc.c_str() + pos + 1);
            loc.erase(pos);

            return true;
        };

        int a = 0;
        int b = 0;

        if (peel(a)) {
            if (peel(b)) {
                p.line = b;
                p.column = a;
            } else {
                p.line = a;
            }
        }

        p.file = trimmed(loc);
    }

    // Parse: src/main.cpp(12,5)
    static void parseMsvcLocation(const std::string &loc, Problem &p)
    {
        const auto open = loc.rfind('(');

        if (open == std::string::npos || loc.back() != ')') {
            p.file = loc;
            return;
        }

        p.file = trimmed(loc.substr(0, open));

        const std::string inside = loc.substr(open + 1, loc.size() - open - 2);

        int l = 0;
        int c = 0;

        const int got = std::sscanf(inside.c_str(), "%d,%d", &l, &c);

        if (got >= 1)
            p.line = l;

        if (got == 2)
            p.column = c;
    }

    static int numberAfter(const std::string &low, const char *key)
    {
        const auto pos = low.find(key);

        if (pos == std::string::npos)
            return 0;

        std::size_t i = pos + std::char_traits<char>::length(key);

        if (i >= low.size() || !std::isdigit(static_cast<unsigned char>(low[i])))
            return 0;

        return std::atoi(low.c_str() + i);
    }

    static bool parseAverestLocation(const std::string &line, int &lineNumber, int &columnNumber)
    {
        const std::string low = lowered(line);

        if (low.find("between line") == std::string::npos)
            return false;

        const auto firstLine = low.find("line ");
        const auto firstColumn = low.find("column ");

        if (firstLine == std::string::npos || firstColumn == std::string::npos)
            return false;

        lineNumber = numberAfter(low.substr(firstLine), "line ");
        columnNumber = numberAfter(low.substr(firstColumn), "column ");

        return true;
    }

    // ----------------------------------------------------
    // PROBLEMS: diagnostic recognition
    // ----------------------------------------------------

    static bool parseProblemLine(const std::string &rawLine, std::size_t logLine, Problem &out)
    {
        const std::string line = trimmed(stripAnsi(rawLine));

        if (line.empty())
            return false;

        const std::string low = lowered(line);

        out = Problem{};
        out.logLine = logLine;

        struct Key
        {
            const char *text;
            Severity severity;
        };

        // 1. GCC / Clang
        // file.cpp:12:5: error: message
        static const Key gnu[] = {{": fatal error:", Severity::Error},
                                  {": error:", Severity::Error},
                                  {": warning:", Severity::Warning}};

        for (const Key &k : gnu) {
            const auto pos = low.find(k.text);

            if (pos != std::string::npos && pos > 0) {
                out.severity = k.severity;

                parseGnuLocation(line.substr(0, pos), out);

                out.message = trimmed(line.substr(pos + std::string(k.text).size()));

                return true;
            }
        }

        // 2. MSVC
        // file.cpp(12,5): error C2065: message
        static const Key msvc[] = {{"): fatal error ", Severity::Error},
                                   {"): error ", Severity::Error},
                                   {"): warning ", Severity::Warning}};

        for (const Key &k : msvc) {
            const auto pos = low.find(k.text);

            if (pos != std::string::npos) {
                out.severity = k.severity;

                parseMsvcLocation(line.substr(0, pos + 1), out);

                out.message = trimmed(line.substr(pos + std::string(k.text).size()));

                return true;
            }
        }

        // 3. Generic tagged diagnostics
        // Error: message
        // [ERROR] message
        // Warning - message
        static const Key tagged[] = {{"error", Severity::Error},
                                     {"fatal", Severity::Error},
                                     {"exception", Severity::Error},
                                     {"warning", Severity::Warning},
                                     {"warn", Severity::Warning}};

        const std::size_t start = low[0] == '[' ? 1 : 0;

        for (const Key &k : tagged) {
            const std::size_t len = std::string(k.text).size();

            if (low.compare(start, len, k.text) != 0)
                continue;

            std::size_t after = start + len;

            if (after < low.size() && std::isalnum(static_cast<unsigned char>(low[after])))
                continue;

            while (after < line.size() && std::strchr("]: -", line[after])) {
                ++after;
            }

            out.severity = k.severity;

            out.message = after < line.size() ? line.substr(after) : line;

            out.line = numberAfter(low, "line ");
            out.column = std::max(numberAfter(low, "column "), numberAfter(low, "col "));

            return true;
        }

        // 4. Averest parser diagnostics
        // parse error at token Some(ID "input")
        if (low.find("parse error") != std::string::npos) {
            out.severity = Severity::Error;
            out.message = line;

            out.line = numberAfter(low, "line ");

            out.column = numberAfter(low, "column ");

            return true;
        }

        // 4. Embedded diagnostics
        // Quartz parser error: unexpected token at line 4, column 7
        static const Key embedded[] = {{"error:", Severity::Error}, {"warning:", Severity::Warning}};

        for (const Key &k : embedded) {
            if (low.find(k.text) != std::string::npos) {
                out.severity = k.severity;
                out.message = line;

                out.line = numberAfter(low, "line ");
                out.column = std::max(numberAfter(low, "column "), numberAfter(low, "col "));

                return true;
            }
        }

        return false;
    }
    // ----------------------------------------------------
    // PROBLEMS: collect and cache diagnostics
    // ----------------------------------------------------

    static const std::vector<Problem> &collectProblems(const std::string &log)
    {
        static std::vector<Problem> problems;
        static std::string cachedLog;

        // Avoid parsing the same console log every frame.
        if (log == cachedLog)
            return problems;

        cachedLog = log;
        problems.clear();

        std::istringstream stream(log);
        std::string line;

        std::size_t index = 0;
        Problem p;

        while (std::getline(stream, line)) {
            if (parseProblemLine(line, index, p)) {
                problems.push_back(p);
            } else if (!problems.empty()) {
                int lineNumber = 0;
                int columnNumber = 0;

                if (parseAverestLocation(line, lineNumber, columnNumber)) {
                    problems.back().line = lineNumber;
                    problems.back().column = columnNumber;
                    problems.back().hasLocation = true;
                }
            }

            ++index;
        }

        return problems;
    }

    // ----------------------------------------------------
    // PROBLEMS: format source locations
    // ----------------------------------------------------

    static std::string locationText(const Problem &p, bool fullPath)
    {
        std::string text = p.file.empty()
                               ? std::string()
                               : (fullPath ? p.file
                                           : std::filesystem::path(p.file).filename().string());

        if (p.hasLocation || p.line > 0) {
            if (!text.empty())
                text += ":";
            else
                text = "line ";

            text += std::to_string(p.line);

            if (p.column > 0)
                text += ":" + std::to_string(p.column);
        }

        return text.empty() ? "-" : text;
    }
};
