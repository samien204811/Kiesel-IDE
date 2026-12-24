#pragma once

#include "imgui.h"

#include <algorithm>
#include <atomic>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <stdio.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cmath>
#include <cstdio>

#endif

class TerminalPanel {
public:
    // Optional: point the terminal at your project folder
    static void setWorkingDirectory(const std::filesystem::path &dir) {
        auto &t = get();
        std::error_code ec;
        if (std::filesystem::is_directory(dir, ec))
            t.cwd = std::filesystem::weakly_canonical(dir, ec);
    }

    static void shutdown() { get().stop(true); }

    // In TerminalPanel.hpp, replace the whole render() function (up to, not including,
    // the next "private:") with this block, and add: #include <cmath> and <cstdio>

    static void render() {
        auto &t = get();
        const bool busy = t.running.load();
        const double now = ImGui::GetTime();

        // Track when a command starts and how it ended
        static bool wasBusy = false, failed = false, jump = false;
        static double started = 0.0, finished = -10.0, elapsed = 0.0;
        if (busy && !wasBusy) started = now;
        if (!busy && wasBusy) {
            finished = now;
            elapsed = now - started;
            std::lock_guard<std::mutex> lock(t.mutex);
            failed = !t.lines.empty() && t.lines.back().kind == Kind::Error;
        }
        wasBusy = busy;

        const ImVec4 bg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
        const ImVec4 blue(0.26f, 0.59f, 0.98f, 1.0f), good(0.30f, 0.74f, 0.55f, 1.0f),
                bad(0.93f, 0.38f, 0.40f, 1.0f);
        const ImVec4 state = busy ? blue : failed ? bad : good;

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, alpha(blue, 0.12f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, alpha(blue, 0.28f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, alpha(blue, 0.42f));

        // ---- status pill + working directory ----
        char status[48];
        if (busy) std::snprintf(status, sizeof(status), "Running %.1fs", now - started);
        else if (finished > 0.0)
            std::snprintf(status, sizeof(status), "%s in %.1fs", failed ? "Failed" : "Done", elapsed);
        else std::snprintf(status, sizeof(status), "Ready");

        ImDrawList *dl = ImGui::GetWindowDrawList();
        const float h = ImGui::GetFrameHeight();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float pillW = ImGui::CalcTextSize(status).x + 36.0f;
        dl->AddRectFilled(p, ImVec2(p.x + pillW, p.y + h), color(alpha(state, 0.16f)), h * 0.5f);
        const ImVec2 dot(p.x + 14.0f, p.y + h * 0.5f);
        if (busy) {
            // spinner
            const float a = static_cast<float>(now) * 7.0f;
            dl->PathArcTo(dot, 5.0f, a, a + 4.2f, 20);
            dl->PathStroke(color(state), 0, 2.0f);
        } else {
            dl->AddCircleFilled(dot, 4.0f, color(state));
        }
        dl->AddText(ImVec2(p.x + 26.0f, p.y + (h - ImGui::GetFontSize()) * 0.5f), color(state), status);
        ImGui::Dummy(ImVec2(pillW, h));
        ImGui::SameLine(0.0f, 12.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", t.cwd.string().c_str());

        // ---- quick commands ----
        std::string run;
        for (const char *chip: {"ls", "git status", "pwd"}) {
            ImGui::BeginDisabled(busy);
            if (ImGui::Button(chip)) run = chip;
            ImGui::EndDisabled();
            ImGui::SameLine(0.0f, 6.0f);
        }
        ImGui::BeginDisabled(!busy);
        if (ImGui::Button("Stop")) t.stop(false);
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, 6.0f);
        if (ImGui::Button("Copy all")) {
            std::string all;
            std::lock_guard<std::mutex> lock(t.mutex);
            for (const Line &line: t.lines) all += line.text + "\n";
            ImGui::SetClipboardText(all.c_str());
        }
        ImGui::SameLine(0.0f, 6.0f);
        if (ImGui::Button("Clear")) t.clear();

        // ---- output ----
        ImGui::PushStyleColor(ImGuiCol_ChildBg, mix(bg, blue, 0.06f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
        ImGui::BeginChild("TerminalOutput", ImVec2(-16.0f, -(h + 20.0f)), true,
                          ImGuiWindowFlags_HorizontalScrollbar);
        const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;
        {
            std::lock_guard<std::mutex> lock(t.mutex);
            ImDrawList *out = ImGui::GetWindowDrawList();
            const float row = ImGui::GetTextLineHeight() + 6.0f;
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));

            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(t.lines.size()), row);
            while (clipper.Step()) {
                for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                    const Line &line = t.lines[static_cast<std::size_t>(i)];
                    const bool command = line.kind == Kind::Input;
                    const char *text = line.text.c_str() + (command && line.text.size() > 2 ? 2 : 0);
                    const float width = std::max(ImGui::GetContentRegionAvail().x,
                                                 ImGui::CalcTextSize(text).x + 28.0f);

                    ImGui::PushID(i);
                    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + width, a.y + row);
                    const bool clicked = ImGui::InvisibleButton("line", ImVec2(width, row));
                    const bool hover = ImGui::IsItemHovered();

                    if (command || line.kind == Kind::Error || hover) {
                        const ImVec4 tone = line.kind == Kind::Error ? bad : blue;
                        out->AddRectFilled(a, b, color(alpha(tone, command ? 0.16f : 0.08f)), 5.0f);
                        if (command || line.kind == Kind::Error)
                            out->AddRectFilled(a, ImVec2(a.x + 3.0f, b.y), color(tone), 2.0f);
                    }
                    if (command) {
                        // chevron prompt
                        const float y = a.y + row * 0.5f;
                        out->AddLine(ImVec2(a.x + 9, y - 4), ImVec2(a.x + 14, y), color(blue), 2.0f);
                        out->AddLine(ImVec2(a.x + 14, y), ImVec2(a.x + 9, y + 4), color(blue), 2.0f);
                        // Click an earlier command to edit and run it again
                        if (hover) ImGui::SetTooltip("Click to reuse");
                        if (clicked) {
                            std::snprintf(t.input, sizeof(t.input), "%s", text);
                            t.focusInput = true;
                        }
                    }
                    const ImVec4 ink = line.kind == Kind::Error
                                           ? bad
                                           : line.kind == Kind::Info
                                                 ? ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)
                                                 : ImGui::GetStyleColorVec4(ImGuiCol_Text);
                    out->AddText(ImVec2(a.x + 20.0f, a.y + 3.0f), color(ink), text);

                    if (ImGui::BeginPopupContextItem("copy")) {
                        if (ImGui::MenuItem("Copy line")) ImGui::SetClipboardText(text);
                        ImGui::EndPopup();
                    }
                    ImGui::PopID();
                }
            }
            ImGui::PopStyleVar();
        }
        // Follow new output, but leave the view alone if you scrolled up
        if (atBottom || jump) ImGui::SetScrollHereY(1.0f);
        jump = false;
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();

        // ---- prompt bar, glowing in the status colour ----
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const ImVec2 b(a.x + ImGui::GetContentRegionAvail().x - 16.0f, a.y + h + 8.0f);
        const float flash = std::max(0.0f, 1.0f - static_cast<float>(now - finished));
        dl->AddRectFilled(a, b, color(mix(bg, blue, 0.10f)), 10.0f);
        dl->AddRect(a, b, color(alpha(flash > 0.0f ? state : blue, 0.35f + 0.65f * flash)), 10.0f, 0, 1.5f);
        if (busy) {
            // light running along the bar
            const float w = (b.x - a.x) * 0.25f;
            const float x = a.x + std::fmod(static_cast<float>(now) * 0.8f, 1.0f) * (b.x - a.x - w);
            dl->AddRectFilled(ImVec2(x, b.y - 3.0f), ImVec2(x + w, b.y - 1.0f), color(blue), 2.0f);
        }

        ImGui::SetCursorScreenPos(ImVec2(a.x + 12.0f, a.y + 4.0f));
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(blue, ">");
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
        ImGui::SetNextItemWidth(-28.0f);
        ImGui::BeginDisabled(busy);
        const bool submitted = ImGui::InputTextWithHint(
            "##TerminalInput", busy ? "Working..." : "Type a command", t.input, sizeof(t.input),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory,
            &TerminalPanel::historyCallback, &t);
        ImGui::EndDisabled();
        ImGui::PopStyleColor();

        // Refocus before submitting clears the flag
        if (t.focusInput && !busy) {
            ImGui::SetKeyboardFocusHere(-1);
            t.focusInput = false;
        }
        if (submitted) {
            run = t.input;
            t.input[0] = '\0';
        }
        if (!run.empty()) {
            t.historyPos = -1;
            t.submit(run); // called with no lock held
            t.focusInput = jump = true;
        }

        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();
    }

private:
    static ImVec4 alpha(ImVec4 c, float a) {
        c.w = a;
        return c;
    }

    static ImVec4 mix(ImVec4 a, ImVec4 b, float k) {
        return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k, a.w};
    }

    static ImU32 color(const ImVec4 &c) { return ImGui::GetColorU32(c); }

private:
    enum class Kind { Input, Output, Info, Error };

    struct Line {
        Kind kind;
        std::string text;
    };

    static constexpr std::size_t kMaxLines = 5000;

    std::mutex mutex;
    std::deque<Line> lines;
    std::thread worker;
    std::atomic<bool> running{false};
    std::atomic<int> childPid{0};
    std::filesystem::path cwd = std::filesystem::current_path();
    std::vector<std::string> history;
    int historyPos = -1;
    char input[1024] = {0};
    bool scrollToBottom = false;
    bool focusInput = true;
    bool cancelled = false;

    static TerminalPanel &get() {
        static TerminalPanel instance;
        return instance;
    }

    TerminalPanel() {
        push(Kind::Info, "Integrated terminal. Commands run in the system shell.");
        push(Kind::Info,
             "Built-ins: cd, clear.  Up/Down: history.  Stop: cancel a running command.");
    }

    ~TerminalPanel() { stop(true); }

    // ----------------------------------------------------
    // OUTPUT BUFFER
    // ----------------------------------------------------

    void push(Kind kind, std::string text) {
        std::lock_guard<std::mutex> lock(mutex);
        lines.push_back({kind, std::move(text)});
        while (lines.size() > kMaxLines)
            lines.pop_front();
        scrollToBottom = true;
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mutex);
        lines.clear();
    }

    // Remove ANSI colour / cursor sequences, normalise tabs and carriage returns
    static std::string clean(const std::string &raw) {
        std::string out;
        out.reserve(raw.size());

        for (std::size_t i = 0; i < raw.size(); ++i) {
            const auto c = static_cast<unsigned char>(raw[i]);

            if (c == 0x1b && i + 1 < raw.size()) {
                if (raw[i + 1] == '[') {
                    i += 2;
                    while (i < raw.size()
                           && !(static_cast<unsigned char>(raw[i]) >= 0x40
                                && static_cast<unsigned char>(raw[i]) <= 0x7e))
                        ++i;
                } else if (raw[i + 1] == ']') {
                    i += 2;
                    while (i < raw.size() && raw[i] != '\a'
                           && !(raw[i] == 0x1b && i + 1 < raw.size() && raw[i + 1] == '\\'))
                        ++i;
                    if (i < raw.size() && raw[i] == 0x1b)
                        ++i;
                }
                continue;
            }

            if (c == '\t')
                out += "    ";
            else if (c == '\r')
                out.clear(); // progress bars: keep only the last rewrite of the line
            else if (c >= 0x20 || c == '\n')
                out += static_cast<char>(c);
        }

        return out;
    }

    // Feed raw bytes from the child; emits complete lines, keeps the remainder
    void feed(std::string &pending, const char *data, std::size_t size) {
        pending.append(data, size);

        std::size_t newline;
        while ((newline = pending.find('\n')) != std::string::npos) {
            push(Kind::Output, clean(pending.substr(0, newline)));
            pending.erase(0, newline + 1);
        }
    }

    void flush(std::string &pending) {
        if (!pending.empty())
            push(Kind::Output, clean(pending));
        pending.clear();
    }

    // ----------------------------------------------------
    // COMMANDS
    // ----------------------------------------------------

    void submit(const std::string &raw) {
        std::string command = raw;
        command.erase(0, command.find_first_not_of(" \t"));
        command.erase(command.find_last_not_of(" \t") + 1);

        if (command.empty())
            return;

        history.push_back(command);
        push(Kind::Input, "$ " + command);

        if (command == "clear" || command == "cls") {
            clear();
            return;
        }

        if (command == "cd" || command.rfind("cd ", 0) == 0) {
            changeDirectory(command.size() > 3 ? command.substr(3) : std::string());
            return;
        }

        if (worker.joinable())
            worker.join();

        cancelled = false;
        running = true;
        worker = std::thread(&TerminalPanel::runCommand, this, command, cwd);
    }

    void changeDirectory(std::string target) {
        target.erase(0, target.find_first_not_of(" \t"));
        target.erase(target.find_last_not_of(" \t") + 1);

        if (target.size() >= 2 && target.front() == '"' && target.back() == '"')
            target = target.substr(1, target.size() - 2);

        if (target.empty() || target[0] == '~') {
#ifdef _WIN32
            const char *home = std::getenv("USERPROFILE");
#else
            const char *home = std::getenv("HOME");
#endif
            target = std::string(home ? home : ".") + (target.size() > 1 ? target.substr(1) : "");
        }

        std::filesystem::path next(target);
        if (next.is_relative())
            next = cwd / next;

        std::error_code ec;
        next = std::filesystem::weakly_canonical(next, ec);

        if (!ec && std::filesystem::is_directory(next, ec))
            cwd = next;
        else
            push(Kind::Error, "cd: no such directory: " + target);
    }

    void stop(bool wait) {
        cancelled = true;
#ifndef _WIN32
        const int pid = childPid.load();
        if (pid > 0)
            ::kill(-pid, SIGTERM); // whole process group, so pipelines die too
#endif
        if (wait && worker.joinable())
            worker.join();
    }

    void runCommand(const std::string &command, const std::filesystem::path &dir) {
        std::string pending;
        int code = 0;

#ifdef _WIN32
        const std::string full = "cd /d \"" + dir.string() + "\" && " + command + " 2>&1";
        FILE *pipe = _popen(full.c_str(), "r");

        if (!pipe) {
            push(Kind::Error, "Failed to start the command.");
            running = false;
            return;
        }

        char buffer[4096];
        std::size_t n;
        while ((n = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0)
            feed(pending, buffer, n);

        code = _pclose(pipe);
#else
        int fds[2];
        if (pipe(fds) != 0) {
            push(Kind::Error, "Failed to create a pipe.");
            running = false;
            return;
        }

        const pid_t pid = fork();

        if (pid < 0) {
            close(fds[0]);
            close(fds[1]);
            push(Kind::Error, "Failed to fork.");
            running = false;
            return;
        }

        if (pid == 0) {
            setpgid(0, 0);
            dup2(fds[1], STDOUT_FILENO);
            dup2(fds[1], STDERR_FILENO);
            close(fds[0]);
            close(fds[1]);

            const int devNull = open("/dev/null", O_RDONLY); // no stdin: nothing waits for input
            if (devNull >= 0) {
                dup2(devNull, STDIN_FILENO);
                close(devNull);
            }

            if (chdir(dir.c_str()) != 0)
                _exit(126);

            execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char *>(nullptr));
            _exit(127);
        }

        setpgid(pid, pid);
        childPid = pid;
        close(fds[1]);

        char buffer[4096];
        for (;;) {
            const ssize_t n = read(fds[0], buffer, sizeof(buffer));
            if (n > 0)
                feed(pending, buffer, static_cast<std::size_t>(n));
            else if (n < 0 && errno == EINTR)
                continue;
            else
                break;
        }

        close(fds[0]);

        int status = 0;
        waitpid(pid, &status, 0);
        childPid = 0;

        if (WIFEXITED(status))
            code = WEXITSTATUS(status);
        else if (WIFSIGNALED(status))
            code = 128 + WTERMSIG(status);
#endif

        flush(pending);

        if (cancelled)
            push(Kind::Info, "[cancelled]");
        else if (code != 0)
            push(Kind::Error, "[exit code " + std::to_string(code) + "]");

        running = false;
    }

    // ----------------------------------------------------
    // HISTORY (Up / Down arrows)
    // ----------------------------------------------------

    static int historyCallback(ImGuiInputTextCallbackData *data) {
        auto *t = static_cast<TerminalPanel *>(data->UserData);

        if (data->EventFlag != ImGuiInputTextFlags_CallbackHistory || t->history.empty())
            return 0;

        const int size = static_cast<int>(t->history.size());

        if (data->EventKey == ImGuiKey_UpArrow) {
            if (t->historyPos == -1)
                t->historyPos = size - 1;
            else if (t->historyPos > 0)
                --t->historyPos;
        } else if (data->EventKey == ImGuiKey_DownArrow) {
            if (t->historyPos != -1 && ++t->historyPos >= size)
                t->historyPos = -1;
        }

        const char *text = t->historyPos == -1
                               ? ""
                               : t->history[static_cast<std::size_t>(t->historyPos)].c_str();

        data->DeleteChars(0, data->BufTextLen);
        data->InsertChars(0, text);
        return 0;
    }
};
