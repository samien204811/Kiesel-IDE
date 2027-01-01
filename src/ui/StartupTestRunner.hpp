#pragma once

#include <algorithm>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace StartupTestRunner {
    enum class TestState {
        Pending,
        Running,
        Passed,
        Failed
    };

    struct TestEntry {
        std::string name;
        TestState state = TestState::Pending;
    };

    struct Snapshot {
        std::vector<TestEntry> tests;
        bool started = false;
        bool finished = false;
        bool passed = false;
        std::string error;
        int exitCode = -1;

        std::size_t passedCount() const {
            return static_cast<std::size_t>(std::count_if(
                tests.begin(), tests.end(),
                [](const TestEntry &t) { return t.state == TestState::Passed; }));
        }

        std::size_t failedCount() const {
            return static_cast<std::size_t>(std::count_if(
                tests.begin(), tests.end(),
                [](const TestEntry &t) { return t.state == TestState::Failed; }));
        }

        std::size_t completedCount() const {
            return passedCount() + failedCount();
        }
    };

    class Runner {
    public:
        Runner() = default;

        Runner(const Runner &) = delete;

        Runner &operator=(const Runner &) = delete;

        ~Runner() {
            if (worker_.joinable()) {
                worker_.join();
            }
        }

        void start(const std::filesystem::path &executable) {
            std::lock_guard<std::mutex> lock(mutex_);

            if (snapshot_.started) {
                return;
            }

            snapshot_.started = true;

            static const char *names[] = {
                "MqrzCompilerTest",
                "MqrzBytecodeFormatTest",
                "MqrzLexerTest",
                "MqrzCompilerDiagnosticsTest",
                "MqrzBytecodeBoundaryTest",
                "MqrzKdpProtocolTest",
                "MqrzSerialPortTest",
                "MqrzKdpSessionTest",
                "MqrzKdpUiControllerTest",
               "OllamaClientTest"
            };

            for (const char *name: names) {
                snapshot_.tests.push_back({name, TestState::Pending});
            }

            worker_ = std::thread([this, executable]() {
                run(executable);
            });
        }

        Snapshot getSnapshot() const {
            std::lock_guard<std::mutex> lock(mutex_);
            return snapshot_;
        }

    private:
        mutable std::mutex mutex_;
        Snapshot snapshot_;
        std::thread worker_;

        void processLine(const std::string &line) {
            constexpr const char *runningPrefix = "[RUNNING] ";
            constexpr const char *passedPrefix = "[PASSED] ";
            constexpr const char *failedPrefix = "[FAILED] ";

            std::lock_guard<std::mutex> lock(mutex_);

            auto update = [this](const std::string &name, TestState state) {
                auto it = std::find_if(
                    snapshot_.tests.begin(), snapshot_.tests.end(),
                    [&name](const TestEntry &entry) {
                        return entry.name == name;
                    });

                if (it != snapshot_.tests.end()) {
                    it->state = state;
                }
            };

            if (line.rfind(runningPrefix, 0) == 0) {
                update(line.substr(std::char_traits<char>::length(runningPrefix)),
                       TestState::Running);
            } else if (line.rfind(passedPrefix, 0) == 0) {
                update(line.substr(std::char_traits<char>::length(passedPrefix)),
                       TestState::Passed);
            } else if (line.rfind(failedPrefix, 0) == 0) {
                update(line.substr(std::char_traits<char>::length(failedPrefix)),
                       TestState::Failed);
            }
        }

        void run(const std::filesystem::path &executable) {
            if (!std::filesystem::exists(executable)) {
                finishWithError("MasterTest executable was not found: " +
                                executable.string());
                return;
            }

            int pipeFD[2] = {-1, -1};
            if (pipe(pipeFD) != 0) {
                finishWithError("Could not create test output pipe.");
                return;
            }

            posix_spawn_file_actions_t actions;
            posix_spawn_file_actions_init(&actions);
            posix_spawn_file_actions_adddup2(&actions, pipeFD[1], STDOUT_FILENO);
            posix_spawn_file_actions_adddup2(&actions, pipeFD[1], STDERR_FILENO);
            posix_spawn_file_actions_addclose(&actions, pipeFD[0]);
            posix_spawn_file_actions_addclose(&actions, pipeFD[1]);

            pid_t child = -1;
            const std::string executableString = executable.string();
            char *const arguments[] = {
                const_cast<char *>(executableString.c_str()),
                nullptr
            };

            const int spawnResult = posix_spawn(
                &child, executableString.c_str(), &actions, nullptr,
                arguments, environ);

            posix_spawn_file_actions_destroy(&actions);
            close(pipeFD[1]);

            if (spawnResult != 0) {
                close(pipeFD[0]);
                finishWithError("Could not launch MasterTest. Error code: " +
                                std::to_string(spawnResult));
                return;
            }

            std::string pending;
            char buffer[1024];

            for (;;) {
                const ssize_t count = read(pipeFD[0], buffer, sizeof(buffer));
                if (count > 0) {
                    pending.append(buffer, static_cast<std::size_t>(count));

                    std::size_t newline;
                    while ((newline = pending.find('\n')) != std::string::npos) {
                        processLine(pending.substr(0, newline));
                        pending.erase(0, newline + 1);
                    }
                } else if (count == 0) {
                    break;
                } else {
                    break;
                }
            }

            close(pipeFD[0]);

            if (!pending.empty()) {
                processLine(pending);
            }

            int status = 0;
            if (waitpid(child, &status, 0) < 0) {
                finishWithError("Could not collect MasterTest process status.");
                return;
            }

            std::lock_guard<std::mutex> lock(mutex_);

            if (WIFEXITED(status)) {
                snapshot_.exitCode = WEXITSTATUS(status);
            } else {
                snapshot_.exitCode = -1;
            }

            // Any test not explicitly passed is considered failed if the
            // aggregate runner exits unsuccessfully.
            if (snapshot_.exitCode != 0) {
                for (auto &test: snapshot_.tests) {
                    if (test.state != TestState::Passed) {
                        test.state = TestState::Failed;
                    }
                }
            }

            snapshot_.passed =
                    snapshot_.exitCode == 0 &&
                    snapshot_.failedCount() == 0 &&
                    snapshot_.passedCount() == snapshot_.tests.size();

            snapshot_.finished = true;
        }

        void finishWithError(const std::string &message) {
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot_.error = message;
            snapshot_.finished = true;
            snapshot_.passed = false;

            for (auto &test: snapshot_.tests) {
                if (test.state != TestState::Passed) {
                    test.state = TestState::Failed;
                }
            }
        }
    };

    inline Runner &instance() {
        static Runner runner;
        return runner;
    }
} // namespace StartupTestRunner
