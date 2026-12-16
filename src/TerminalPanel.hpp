#pragma once

#include "imgui.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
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
#endif

class TerminalPanel
{
public:
    // Optional: point the terminal at your project folder
    static void setWorkingDirectory(const std::filesystem::path &dir)
    {
        auto &t = get();
        std::error_code ec;
        if (std::filesystem::is_directory(dir, ec))
            t.cwd = std::filesystem::weakly_canonical(dir, ec);
    }

    static void shutdown() { get().stop(true); }

    static void render()
    {
        auto &t = get();

        // ---- header: working directory + actions ----
        const bool busy = t.running.load();

        ImGui::TextDisabled("%s", t.cwd.string().c_str());

        const float clearW = ImGui::CalcTextSize("Clear").x + 20.0f;
        const float stopW = ImGui::CalcTextSize("Stop").x + 20.0f;
        ImGui::SameLine();
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),
                                      ImGui::GetContentRegionMax().x - clearW - stopW - 24.0f));

        ImGui::BeginDisabled(!busy);
        if (ImGui::SmallButton("Stop"))
            t.stop(false);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear"))
            t.clear();

        // ---- output ----
        const float footer = ImGui::GetFrameHeightWithSpacing() + 6.0f;

        ImGui::BeginChild("TerminalOutput",
                          ImVec2(-16.0f, -footer),
                          true,
                          ImGuiWindowFlags_HorizontalScrollbar);
        {
            std::lock_guard<std::mutex> lock(t.mutex);

            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(t.lines.size()));
            while (clipper.Step()) {
                for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                    const Line &line = t.lines[static_cast<std::size_t>(i)];
                    ImVec4 color = ImGui::GetStyleColorVec4(ImGuiCol_Text);

                    if (line.kind == Kind::Input)
                        color = ImVec4(0.90f, 0.60f, 0.30f, 1.0f);
                    else if (line.kind == Kind::Info)
                        color = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
                    else if (line.kind == Kind::Error)
                        color = ImVec4(0.90f, 0.42f, 0.42f, 1.0f);

                    ImGui::PushStyleColor(ImGuiCol_Text, color);
                    ImGui::TextUnformatted(line.text.c_str());
                    ImGui::PopStyleColor();
                }
            }
        }

        // Stay pinned to the bottom unless the user scrolled up
        if (t.scrollToBottom || ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f)
            ImGui::SetScrollHereY(1.0f);
        t.scrollToBottom = false;

        ImGui::EndChild();

        // ---- input row ----
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImVec4(0.90f, 0.60f, 0.30f, 1.0f), busy ? "..." : "$");
        ImGui::SameLine();

        ImGui::SetNextItemWidth(-16.0f);
        ImGui::BeginDisabled(busy);

        const bool submitted = ImGui::InputText("##TerminalInput",
                                                t.input,
                                                sizeof(t.input),
                                                ImGuiInputTextFlags_EnterReturnsTrue
                                                    | ImGuiInputTextFlags_CallbackHistory,
                                                &TerminalPanel::historyCallback,
                                                &t);
        ImGui::EndDisabled();

        if (submitted) {
            const std::string command = t.input;
            t.input[0] = '\0';
            t.historyPos = -1;
            t.submit(command);
            t.focusInput = true;
        }

        // Re-focus after a command finishes, or after submitting
        if (t.focusInput && !t.running.load()) {
            ImGui::SetKeyboardFocusHere(-1);
            t.focusInput = false;
        }
    }

private:
    enum class Kind { Input, Output, Info, Error };

    struct Line
    {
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

    static TerminalPanel &get()
    {
        static TerminalPanel instance;
        return instance;
    }

    TerminalPanel()
    {
        push(Kind::Info, "Integrated terminal. Commands run in the system shell.");
        push(Kind::Info,
             "Built-ins: cd, clear.  Up/Down: history.  Stop: cancel a running command.");
    }

    ~TerminalPanel() { stop(true); }

    // ----------------------------------------------------
    // OUTPUT BUFFER
    // ----------------------------------------------------

    void push(Kind kind, std::string text)
    {
        std::lock_guard<std::mutex> lock(mutex);
        lines.push_back({kind, std::move(text)});
        while (lines.size() > kMaxLines)
            lines.pop_front();
        scrollToBottom = true;
    }

    void clear()
    {
        std::lock_guard<std::mutex> lock(mutex);
        lines.clear();
    }

    // Remove ANSI colour / cursor sequences, normalise tabs and carriage returns
    static std::string clean(const std::string &raw)
    {
        std::string out;
        out.reserve(raw.size());

        for (std::size_t i = 0; i < raw.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(raw[i]);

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
    void feed(std::string &pending, const char *data, std::size_t size)
    {
        pending.append(data, size);

        std::size_t newline;
        while ((newline = pending.find('\n')) != std::string::npos) {
            push(Kind::Output, clean(pending.substr(0, newline)));
            pending.erase(0, newline + 1);
        }
    }

    void flush(std::string &pending)
    {
        if (!pending.empty())
            push(Kind::Output, clean(pending));
        pending.clear();
    }

    // ----------------------------------------------------
    // COMMANDS
    // ----------------------------------------------------

    void submit(const std::string &raw)
    {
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

    void changeDirectory(std::string target)
    {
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

    void stop(bool wait)
    {
        cancelled = true;
#ifndef _WIN32
        const int pid = childPid.load();
        if (pid > 0)
            ::kill(-pid, SIGTERM); // whole process group, so pipelines die too
#endif
        if (wait && worker.joinable())
            worker.join();
    }

    void runCommand(std::string command, std::filesystem::path dir)
    {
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

    static int historyCallback(ImGuiInputTextCallbackData *data)
    {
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