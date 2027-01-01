#pragma once

#include <mutex>
#include <string>
#include <thread>
#include <filesystem>
#include <cstdlib>

#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace StartupIntegrityRunner {

    struct Snapshot {
        bool started = false;
        bool finished = false;
        bool passed = false;
        std::string error;
        std::string output;
        int exitCode = -1;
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

        void start(
            const std::filesystem::path &executable,
            const std::filesystem::path &projectRoot,
            const std::filesystem::path &manifest
        ) {
            std::lock_guard<std::mutex> lock(mutex_);

            if (snapshot_.started) {
                return;
            }

            snapshot_.started = true;

            worker_ = std::thread([this, executable, projectRoot, manifest]() {
                run(executable, projectRoot, manifest);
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

        void finishWithError(const std::string &message) {
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot_.error = message;
            snapshot_.finished = true;
            snapshot_.passed = false;
        }

        void appendOutput(const std::string &text) {
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot_.output += text;

            constexpr std::size_t maxOutput = 32768;
            if (snapshot_.output.size() > maxOutput) {
                snapshot_.output.erase(
                    0, snapshot_.output.size() - maxOutput
                );
            }
        }

        void run(
            const std::filesystem::path &executable,
            const std::filesystem::path &projectRoot,
            const std::filesystem::path &manifest
        ) {
            namespace fs = std::filesystem;

            if (!fs::is_regular_file(executable) ||
                !fs::is_directory(projectRoot) ||
                !fs::is_regular_file(manifest)) {
                finishWithError(
                    "Integrity verifier, project root, or manifest is unavailable."
                );
                return;
            }

            int pipeFD[2] = {-1, -1};

            if (pipe(pipeFD) != 0) {
                finishWithError("Could not create integrity output pipe.");
                return;
            }

            posix_spawn_file_actions_t actions;
            posix_spawn_file_actions_init(&actions);

            posix_spawn_file_actions_adddup2(
                &actions, pipeFD[1], STDOUT_FILENO
            );
            posix_spawn_file_actions_adddup2(
                &actions, pipeFD[1], STDERR_FILENO
            );
            posix_spawn_file_actions_addclose(&actions, pipeFD[0]);
            posix_spawn_file_actions_addclose(&actions, pipeFD[1]);

            const std::string exe = executable.string();
            const std::string root = projectRoot.string();
            const std::string reference = manifest.string();

            char *const arguments[] = {
                const_cast<char *>(exe.c_str()),
                const_cast<char *>("verify"),
                const_cast<char *>(root.c_str()),
                const_cast<char *>(reference.c_str()),
                nullptr
            };

            pid_t child = -1;

            const int result = posix_spawn(
                &child, exe.c_str(), &actions, nullptr, arguments, environ
            );

            posix_spawn_file_actions_destroy(&actions);
            close(pipeFD[1]);

            if (result != 0) {
                close(pipeFD[0]);
                finishWithError(
                    "Could not launch integrity verifier. Error code: " +
                    std::to_string(result)
                );
                return;
            }

            char buffer[2048];

            for (;;) {
                const ssize_t count = read(pipeFD[0], buffer, sizeof(buffer));

                if (count > 0) {
                    appendOutput(
                        std::string(buffer, static_cast<std::size_t>(count))
                    );
                } else {
                    break;
                }
            }

            close(pipeFD[0]);

            int status = 0;
            if (waitpid(child, &status, 0) < 0) {
                finishWithError(
                    "Could not collect integrity verifier process status."
                );
                return;
            }

            std::lock_guard<std::mutex> lock(mutex_);

            snapshot_.exitCode =
                WIFEXITED(status) ? WEXITSTATUS(status) : -1;

            snapshot_.passed = snapshot_.exitCode == 0;
            snapshot_.finished = true;

            if (!snapshot_.passed) {
                snapshot_.error =
                    "Project integrity verification failed.";
            }
        }
    };

    inline Runner &instance() {
        static Runner runner;
        return runner;
    }

}
