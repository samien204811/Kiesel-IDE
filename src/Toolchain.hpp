#pragma once

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <fcntl.h>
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

        [[nodiscard]] bool success() const { return started && !terminatedBySignal && exitCode == 0; }
    };

    // ========================================================
    // SHARED PROCESS RUNNER
    // ========================================================

    namespace detail {
        inline CommandResult runProcess(const std::string &binaryPath,
                                        const std::vector<std::string> &arguments,
                                        const fs::path &workDir,
                                        const char *toolLabel) {
            CommandResult result;

            int pipeFD[2];
            if (pipe(pipeFD) != 0) {
                result.output = std::string(toolLabel) + ": Failed to create pipe: " + std::strerror(errno) + "\n";
                return result;
            }

            fcntl(pipeFD[0], F_SETFD, FD_CLOEXEC);
            fcntl(pipeFD[1], F_SETFD, FD_CLOEXEC);

            const pid_t pid = fork();
            if (pid < 0) {
                result.output = std::string(toolLabel) + ": Failed to fork: " + std::strerror(errno) + "\n";
                close(pipeFD[0]);
                close(pipeFD[1]);
                return result;
            }

            if (pid == 0) {
                close(pipeFD[0]);

                if (dup2(pipeFD[1], STDOUT_FILENO) < 0 || dup2(pipeFD[1], STDERR_FILENO) < 0) {
                    _exit(126);
                }
                if (pipeFD[1] != STDOUT_FILENO && pipeFD[1] != STDERR_FILENO) {
                    close(pipeFD[1]);
                }

                if (!workDir.empty() && chdir(workDir.c_str()) != 0) {
                    dprintf(STDERR_FILENO, "%s: Cannot access working directory: %s\n",
                            toolLabel, std::strerror(errno));
                    _exit(126);
                }

                std::vector<std::string> storage;
                storage.reserve(arguments.size() + 1);
                storage.push_back(binaryPath);
                for (const auto &arg: arguments) {
                    storage.push_back(arg);
                }

                std::vector<char *> argv;
                argv.reserve(storage.size() + 1);
                for (auto &arg: storage) {
                    argv.push_back(arg.data());
                }
                argv.push_back(nullptr);

                if (binaryPath.find('/') != std::string::npos) {
                    execv(binaryPath.c_str(), argv.data());
                } else {
                    execvp(binaryPath.c_str(), argv.data());
                }

                dprintf(STDERR_FILENO, "%s: Failed to execute %s: %s\n",
                        toolLabel, binaryPath.c_str(), std::strerror(errno));
                _exit(127);
            }

            result.started = true;
            close(pipeFD[1]);

            char buffer[4096];
            ssize_t bytesRead = 0;
            while (true) {
                bytesRead = read(pipeFD[0], buffer, sizeof(buffer));
                if (bytesRead > 0) {
                    result.output.append(buffer, static_cast<std::size_t>(bytesRead));
                } else if (bytesRead < 0 && errno == EINTR) {
                    continue;
                } else {
                    break;
                }
            }
            close(pipeFD[0]);

            int status = 0;
            pid_t waited = -1;
            do {
                waited = waitpid(pid, &status, 0);
            } while (waited < 0 && errno == EINTR);

            if (waited < 0) {
                result.exitCode = -1;
                result.output += std::string(toolLabel) + ": waitpid failed: " + std::strerror(errno) + "\n";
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
    } // namespace detail

    // ========================================================
    // KIESEL VALIDATOR TOOL
    // ========================================================

    class KieselValidatorTool {
    private:
        std::string binaryPath;

        static std::string discoverBinary() {
            // Explicit user configuration takes priority.
            const char *configured = std::getenv("KIESEL_VALIDATOR_PATH");

            if (configured && *configured) {
                fs::path path(configured);
                std::error_code ec;

                if (fs::is_regular_file(path, ec))
                    return fs::absolute(path).string();
            }

            // Default executable supplied by CMake.
#ifdef KIESEL_VALIDATOR_EXECUTABLE
            {
                fs::path path(KIESEL_VALIDATOR_EXECUTABLE);
                std::error_code ec;

                if (fs::is_regular_file(path, ec))
                    return fs::absolute(path).string();
            }
#endif

            // Fallback for manually installed validators.
            const std::vector<fs::path> candidates = {
                "./KieselValidator",
                "./build/KieselValidator",
                "/usr/local/bin/KieselValidator",
                "/opt/homebrew/bin/KieselValidator"
            };

            for (const auto &candidate: candidates) {
                std::error_code ec;

                if (fs::is_regular_file(candidate, ec))
                    return fs::absolute(candidate).string();
            }

            return "KieselValidator";
        }

    public:
        KieselValidatorTool() : binaryPath(discoverBinary()) {
        }

        explicit KieselValidatorTool(std::string executable) : binaryPath(std::move(executable)) {
        }

        void setBinaryPath(const std::string &path) { binaryPath = path; }
        [[nodiscard]] const std::string &getBinaryPath() const { return binaryPath; }

        [[nodiscard]] CommandResult validate(const fs::path &sourceFile, const fs::path &workDir) const {
            std::error_code ec;
            if (!fs::exists(sourceFile, ec) || !fs::is_regular_file(sourceFile, ec)) {
                CommandResult result;
                result.output = "KieselValidator: Source file does not exist.\n";
                return result;
            }

            const fs::path resolvedSource = fs::weakly_canonical(sourceFile, ec);
            const std::string targetArg = ec ? fs::absolute(sourceFile).string() : resolvedSource.string();

            return detail::runProcess(binaryPath, {targetArg}, workDir, "KieselValidator");
        }
    };

    // ========================================================
    // AVEREST TOOLCHAIN
    // ========================================================

    class AverestToolchain {
    private:
        std::string binaryPath;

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

            return "AverestExe";
        }

        [[nodiscard]] CommandResult execute(const std::vector<std::string> &arguments, const fs::path &workDir) const {
            return detail::runProcess(binaryPath, arguments, workDir, "Kiesel");
        }

        [[nodiscard]] CommandResult runPipeline(const std::vector<std::vector<std::string> > &commands,
                                                const fs::path &workDir) const {
            CommandResult combined;
            for (const auto &command: commands) {
                CommandResult current = execute(command, workDir);
                combined.output += current.output;
                combined.started = current.started;
                combined.terminatedBySignal = current.terminatedBySignal;
                combined.signalNumber = current.signalNumber;
                combined.exitCode = current.exitCode;

                if (!current.success()) {
                    return combined;
                }
            }
            return combined;
        }

    public:
        AverestToolchain() : binaryPath(discoverBinary()) {
        }

        explicit AverestToolchain(std::string executable) : binaryPath(std::move(executable)) {
        }

        void setBinaryPath(const std::string &path) { binaryPath = path; }
        [[nodiscard]] const std::string &getBinaryPath() const { return binaryPath; }

        [[nodiscard]] CommandResult runCommand(const std::vector<std::string> &arguments,
                                               const fs::path &workDir) const {
            return execute(arguments, workDir);
        }

        [[nodiscard]] CommandResult compileToAifs(const fs::path &qrzFile, const fs::path &workDir) const {
            return execute({"-qrz2aifs", qrzFile.filename().string()}, workDir);
        }

        [[nodiscard]] CommandResult simulate(const fs::path &qrzFile, int steps, const fs::path &workDir) const {
            CommandResult result;

            result.output += "=== SIMULATION DIAGNOSTICS ===\n";
            result.output += "Input: " + qrzFile.string() + "\n";
            result.output += "Working directory: " + workDir.string() + "\n";

            std::error_code ec;
            if (!fs::exists(qrzFile, ec)) {
                result.exitCode = -1;
                result.output += "[Error] Input file does not exist.\n";
                return result;
            }

            std::vector<std::string> args = {"-simul", qrzFile.filename().string(), "-all", "-log"};
            if (steps > 0) {
                args.push_back("-steps");
                args.push_back(std::to_string(steps));
            }

            result.output += "Running: -simul " + qrzFile.filename().string() + " -all -log\n\n";

            const CommandResult simulation = runCommand(args, workDir);
            result.started = simulation.started;
            result.terminatedBySignal = simulation.terminatedBySignal;
            result.signalNumber = simulation.signalNumber;
            result.exitCode = simulation.exitCode;
            result.output += simulation.output;

            result.output += "\n=== GENERATED FILES ===\n";
            try {
                for (const auto &entry: fs::directory_iterator(workDir, ec)) {
                    if (entry.is_regular_file(ec)) {
                        result.output += entry.path().filename().string();
                        result.output += " (" + std::to_string(entry.file_size(ec)) + " bytes)\n";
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

        [[nodiscard]] CommandResult exportAifText(const fs::path &aifsFile, const fs::path &workDir) const {
            return execute({"-aif2txt", aifsFile.filename().string()}, workDir);
        }

        [[nodiscard]] CommandResult exportCfg(const fs::path &qrzFile, const fs::path &workDir) const {
            const std::string stem = qrzFile.stem().string();
            return runPipeline({
                                   {"-qrz2aifs", qrzFile.filename().string()},
                                   {"-aif2mnc", stem + ".aifs"},
                                   {"-mnc2cfg", stem + ".mnc"}
                               },
                               workDir);
        }

        [[nodiscard]] CommandResult exportDpn(const fs::path &qrzFile, const fs::path &workDir) const {
            const std::string stem = qrzFile.stem().string();
            return runPipeline({
                                   {"-qrz2aifs", qrzFile.filename().string()},
                                   {"-aif2mnc", stem + ".aifs"},
                                   {"-mnc2dpn", stem + ".mnc"}
                               },
                               workDir);
        }

        [[nodiscard]] CommandResult exportSmv(const fs::path &aifsFile, const fs::path &workDir) const {
            return execute({"-aif2smv", aifsFile.filename().string()}, workDir);
        }

        [[nodiscard]] CommandResult exportCrc(const fs::path &aifsFile, const fs::path &workDir) const {
            return execute({"-aif2crc", aifsFile.filename().string()}, workDir);
        }

        [[nodiscard]] CommandResult check(const fs::path &aifsFile, const fs::path &workDir) const {
            return execute({"-check", aifsFile.filename().string()}, workDir);
        }

        [[nodiscard]] CommandResult generateVerificationConditions(const fs::path &aifsFile,
                                                                   const fs::path &workDir) const {
            return execute({"-vcg", aifsFile.filename().string()}, workDir);
        }

        static std::string readFileIfExists(const fs::path &path) {
            std::error_code ec;
            if (!fs::exists(path, ec) || ec) {
                return {};
            }

            std::ifstream input(path, std::ios::binary);
            if (!input.is_open()) {
                return {};
            }

            std::ostringstream stream;
            stream << input.rdbuf();
            return stream.str();
        }
    };
} // namespace kiesel
