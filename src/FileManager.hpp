#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

class FileManager {
public:
    static std::string readFile(const fs::path &path) {
        if (path.empty() || !fs::exists(path))
            return "";
        std::ifstream in(path);
        if (!in)
            return "";
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    static bool writeFile(const fs::path &path, const std::string &content) {
        if (path.empty())
            return false;
        std::ofstream out(path);
        if (!out)
            return false;
        out << content;
        return true;
    }

    static bool deleteFile(const fs::path &path) {
        if (path.empty())
            return false;
        std::error_code ec;
        if (!fs::exists(path, ec))
            return false;
        return fs::remove(path, ec) && !ec;
    }

    static std::vector<fs::path> listFiles(const fs::path &dir) {
        std::vector<fs::path> files;
        std::error_code ec;
        if (dir.empty() || !fs::exists(dir, ec) || !fs::is_directory(dir, ec))
            return files;

        for (const auto &entry: fs::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec))
                continue;
            const auto ext = entry.path().extension().string();
            if (ext == ".qrz" || ext == ".mqrz" || ext == ".mqb"
                || ext == ".aifs" || ext == ".aifm"
                || ext == ".mnc" || ext == ".dot" || ext == ".dpn"
                || ext == ".log" || ext == ".png") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        return files;
    }


    static fs::path createNewModule(const fs::path &dir, const std::string &name) {
        std::string clean = name.empty() ? "NewModule" : name;

        fs::path targetName(clean);

        // Default to Quartz only when no extension was provided.
        if (targetName.extension().empty()) {
            targetName += ".qrz";
        }

        const fs::path target = dir / targetName;

        // Never overwrite an existing file.
        std::error_code ec;
        if (fs::exists(target, ec) || ec) {
            return {};
        }

        if (!writeFile(target, "")) {
            return {};
        }

        return target;
    }
};
