#pragma once

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

namespace kiesel {
    namespace fs = std::filesystem;

    // ========================================================
    // COMMAND RESULT
    // ========================================================

    struct CommandResult {
        int exitCode = -1;
        std::string output;

        bool started = false;
        bool terminatedBySignal = false;
        int signalNumber = 0;

        [[nodiscard]] bool success() const { return started && exitCode == 0; }
    };

    // ========================================================
    // AVER​​EST TOOLCHAIN
    // ========================================================

    class AverestToolchain {
    private:
        std::string binaryPath;

        // ----------------------------------------------------
        // Executable discovery
        // ----------------------------------------------------

        static std::string discoverBinary() {
            const char *configured = std::getenv("AVEREST_PATH");

            if (configured && *configured) {
                fs::path p(configured);

                std::error_code ec;

                if (fs::exists(p, ec) && fs::is_regular_file(p, ec)) {
                    return fs::absolute(p).string();
                }
            }

            const std::vector<fs::path> candidates = {
                "/usr/local/bin/AverestExe",
                "/opt/homebrew/bin/AverestExe",
                "/usr/bin/AverestExe",
                "/opt/local/bin/AverestExe"
            };

            for (const auto &candidate: candidates) {
                std::error_code ec;

                if (fs::exists(candidate, ec) && fs::is_regular_file(candidate, ec)) {
                    return candidate.string();
                }
            }

            // Fall back to PATH lookup.
            return "AverestExe";
        }

        // ----------------------------------------------------
        // Process execution
        // ----------------------------------------------------

        [[nodiscard]] CommandResult execute(const std::vector<std::string> &arguments, const fs::path &workDir) const {
            CommandResult result;

            int pipeFD[2];

            if (pipe(pipeFD) != 0) {
                result.output = "Kiesel: Failed to create pipe: " + std::string(std::strerror(errno))
                                + "\n";

                return result;
            }

            pid_t pid = fork();

            if (pid < 0) {
                result.output = "Kiesel: Failed to fork: " + std::string(std::strerror(errno)) + "\n";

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

                if (!workDir.empty()) {
                    if (chdir(workDir.c_str()) != 0) {
                        dprintf(STDERR_FILENO,
                                "Kiesel: Cannot access working directory: %s\n",
                                std::strerror(errno));

                        _exit(126);
                    }
                }

                std::vector<std::string> storage;
                storage.reserve(arguments.size() + 1);

                storage.push_back(binaryPath);

                for (const auto &arg: arguments)
                    storage.push_back(arg);

                std::vector<char *> argv;
                argv.reserve(storage.size() + 1);

                for (auto &arg: storage)
                    argv.push_back(arg.data());

                argv.push_back(nullptr);

                if (binaryPath.find('/') != std::string::npos) {
                    execv(binaryPath.c_str(), argv.data());
                } else {
                    execvp(binaryPath.c_str(), argv.data());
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
                result.exitCode = -1;
                result.output += "Kiesel: waitpid failed: " + std::string(std::strerror(errno)) + "\n";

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

        // ----------------------------------------------------
        // Pipeline helper
        // ----------------------------------------------------

        [[nodiscard]] CommandResult runPipeline(const std::vector<std::vector<std::string> > &commands,
                                                const fs::path &workDir) const {
            CommandResult combined;

            for (const auto &command: commands) {
                CommandResult current = execute(command, workDir);

                combined.output += current.output;

                if (!current.success()) {
                    combined.exitCode = current.exitCode;
                    combined.started = current.started;
                    combined.terminatedBySignal = current.terminatedBySignal;

                    combined.signalNumber = current.signalNumber;

                    return combined;
                }

                combined.started = true;
                combined.exitCode = 0;
            }

            return combined;
        }

    public:
        // ----------------------------------------------------
        // Constructor
        // ----------------------------------------------------

        AverestToolchain()
            : binaryPath(discoverBinary()) {
        }

        explicit AverestToolchain(std::string executable)
            : binaryPath(std::move(executable)) {
        }

        // ----------------------------------------------------
        // Configuration
        // ----------------------------------------------------

        void setBinaryPath(const std::string &path) { binaryPath = path; }

        [[nodiscard]] const std::string &getBinaryPath() const { return binaryPath; }

        // ----------------------------------------------------
        // Generic command execution
        // ----------------------------------------------------

        [[nodiscard]] CommandResult runCommand(const std::vector<std::string> &arguments,
                                               const fs::path &workDir) const {
            return execute(arguments, workDir);
        }

        // ----------------------------------------------------
        // Quartz -> AIFS
        // ----------------------------------------------------

        [[nodiscard]] CommandResult compileToAifs(const fs::path &qrzFile, const fs::path &workDir) const {
            return execute({"-qrz2aifs", qrzFile.filename().string()}, workDir);
        }

        // ----------------------------------------------------
        // Quartz simulation
        // ----------------------------------------------------

        [[nodiscard]] CommandResult simulate(const fs::path &qrzFile, int steps, const fs::path &workDir) const {
            CommandResult result;

            result.output += "=== SIMULATION DIAGNOSTICS ===\n";
            result.output += "Input: " + qrzFile.string() + "\n";
            result.output += "Working directory: " + workDir.string() + "\n";

            if (!fs::exists(qrzFile)) {
                result.exitCode = -1;
                result.output += "[Error] Input file does not exist.\n";
                return result;
            }

            result.output += "Running: -simul " + qrzFile.filename().string() + " -all -log\n\n";

            auto simulation = runCommand({"-simul", qrzFile.filename().string(), "-all", "-log"},
                                         workDir);

            result.exitCode = simulation.exitCode;
            result.output += simulation.output;

            result.output += "\n=== GENERATED FILES ===\n";

            try {
                for (const auto &entry: fs::directory_iterator(workDir)) {
                    if (entry.is_regular_file()) {
                        result.output += entry.path().filename().string();

                        result.output += " (" + std::to_string(entry.file_size()) + " bytes)\n";
                    }
                }
            } catch (const fs::filesystem_error &e) {
                result.output += "[Filesystem error] ";
                result.output += e.what();
                result.output += '\n';
            }

            result.output += "\n=== END SIMULATION ===\n";

            return result;
        }

        // ----------------------------------------------------
        // AIFS -> Text
        // ----------------------------------------------------

        [[nodiscard]] CommandResult exportAifText(const fs::path &aifsFile, const fs::path &workDir) const {
            return execute({"-aif2txt", aifsFile.filename().string()}, workDir);
        }

        // ----------------------------------------------------
        // Quartz -> CFG
        // ----------------------------------------------------

        [[nodiscard]] CommandResult exportCfg(const fs::path &qrzFile, const fs::path &workDir) const {
            const std::string stem = qrzFile.stem().string();

            return runPipeline({
                                   {"-qrz2aifs", qrzFile.filename().string()},
                                   {"-aif2mnc", stem + ".aifs"},
                                   {"-mnc2cfg", stem + ".mnc"}
                               },
                               workDir);
        }

        // ----------------------------------------------------
        // Quartz -> DPN
        // ----------------------------------------------------

        [[nodiscard]] CommandResult exportDpn(const fs::path &qrzFile, const fs::path &workDir) const {
            const std::string stem = qrzFile.stem().string();

            return runPipeline({
                                   {"-qrz2aifs", qrzFile.filename().string()},
                                   {"-aif2mnc", stem + ".aifs"},
                                   {"-mnc2dpn", stem + ".mnc"}
                               },
                               workDir);
        }

        // ----------------------------------------------------
        // AIFS -> SMV
        // ----------------------------------------------------

        [[nodiscard]] CommandResult exportSmv(const fs::path &aifsFile, const fs::path &workDir) const {
            return execute({"-aif2smv", aifsFile.filename().string()}, workDir);
        }

        // ----------------------------------------------------
        // AIFS -> CRC
        // ----------------------------------------------------

        [[nodiscard]] CommandResult exportCrc(const fs::path &aifsFile, const fs::path &workDir) const {
            return execute({"-aif2crc", aifsFile.filename().string()}, workDir);
        }

        // ----------------------------------------------------
        // Verification
        // ----------------------------------------------------

        [[nodiscard]] CommandResult check(const fs::path &aifsFile, const fs::path &workDir) const {
            return execute({"-check", aifsFile.filename().string()}, workDir);
        }

        [[nodiscard]] CommandResult generateVerificationConditions(const fs::path &aifsFile,
                                                                   const fs::path &workDir) const {
            return execute({"-vcg", aifsFile.filename().string()}, workDir);
        }

        // ----------------------------------------------------
        // File utilities
        // ----------------------------------------------------

        static std::string readFileIfExists(const fs::path &path) {
            std::error_code ec;

            if (!fs::exists(path, ec) || ec)
                return {};

            std::ifstream input(path, std::ios::binary);

            if (!input.is_open())
                return {};

            std::ostringstream stream;
            stream << input.rdbuf();

            return stream.str();
        }
    };
} // namespace kiesel
