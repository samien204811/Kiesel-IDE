#pragma once
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

struct CommandResult {
    int exitCode = 0;
    std::string output;
};

class AverestToolchain {
public:
    std::string binaryPath = "/usr/local/bin/AverestExe";

    CommandResult runCommand(const std::string& args, const std::string& workDir) const {
        std::string cmd = "cd \"" + workDir + "\" && \"" + binaryPath + "\" " + args + " 2>&1";
        std::array<char, 512> buffer{};
        std::string result;

        FILE* pipe = popen(cmd.c_str(), "r");
        if (!pipe) {
            return {-1, "Failed to spawn AverestExe process.\n"};
        }
        while (fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr) {
            result += buffer.data();
        }
        int status = pclose(pipe);
        int code = WIFEXITED(status) ? WEXITSTATUS(status) : status;
        return {code, result};
    }

    static std::string readFileIfExists(const fs::path& path) {
        if (!fs::exists(path)) return "";
        std::ifstream ifs(path);
        std::ostringstream ss;
        ss << ifs.rdbuf();
        return ss.str();
    }
};
