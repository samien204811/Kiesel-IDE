//
// Created by Samien Shrestha on 31/12/2026.
//


#include <CommonCrypto/CommonDigest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace ProjectIntegrity {
    using Digest = std::vector<unsigned char>;
    using Inventory = std::map<std::string, std::string>;

    constexpr const char *kManifestHeader = "KIESELIDE_INTEGRITY_V1";

    std::string sha256(const std::vector<unsigned char> &data) {
        unsigned char hash[CC_SHA256_DIGEST_LENGTH];

        CC_SHA256(
            data.data(),
            static_cast<CC_LONG>(data.size()),
            hash
        );

        std::ostringstream result;
        result << std::hex << std::setfill('0');

        for (unsigned char byte: hash) {
            result << std::setw(2) << static_cast<int>(byte);
        }

        return result.str();
    }

    std::string sha256File(const fs::path &path) {
        std::ifstream file(path, std::ios::binary);

        if (!file) {
            throw std::runtime_error(
                "Cannot open file: " + path.string()
            );
        }

        CC_SHA256_CTX context;
        CC_SHA256_Init(&context);

        char buffer[65536];

        while (file.read(buffer, sizeof(buffer)) || file.gcount() > 0) {
            CC_SHA256_Update(
                &context,
                buffer,
                static_cast<CC_LONG>(file.gcount())
            );
        }

        if (file.bad()) {
            throw std::runtime_error(
                "Error reading file: " + path.string()
            );
        }

        unsigned char hash[CC_SHA256_DIGEST_LENGTH];
        CC_SHA256_Final(hash, &context);

        std::ostringstream result;
        result << std::hex << std::setfill('0');

        for (unsigned char byte: hash) {
            result << std::setw(2) << static_cast<int>(byte);
        }

        return result.str();
    }

    bool included(const fs::path &relative) {
        if (relative.empty()) {
            return false;
        }

        const std::string first = (*relative.begin()).string();

        if (first == "src" || first == "tools") {
            return true;
        }

        if (relative.has_parent_path()) {
            return false;
        }

        const std::string name = relative.filename().string();

        return name == "CMakeLists.txt" ||
               name == "LICENSE" ||
               name == "NOTICE" ||
               name == "README.md" ||
               name == "PROJECT_OVERVIEW.md";
    }

    Inventory collect(const fs::path &root) {
        Inventory inventory;

        fs::recursive_directory_iterator it(
            root,
            fs::directory_options::none
        );

        const fs::recursive_directory_iterator end;

        for (; it != end; ++it) {
            const fs::path path = it->path();
            const fs::path relative = path.lexically_relative(root);

            if (!included(relative)) {
                if (it->is_directory()) {
                    it.disable_recursion_pending();
                }
                continue;
            }

            if (it->is_symlink()) {
                throw std::runtime_error(
                    "Symbolic links are not allowed: " +
                    relative.generic_string()
                );
            }

            if (!it->is_regular_file()) {
                continue;
            }

            const std::string name = relative.generic_string();

            inventory.emplace(name, sha256File(path));
        }

        return inventory;
    }

    Digest fromHex(const std::string &hex) {
        if (hex.size() % 2 != 0) {
            throw std::runtime_error("Invalid hexadecimal value.");
        }

        Digest result;

        for (std::size_t i = 0; i < hex.size(); i += 2) {
            unsigned int value = 0;
            std::istringstream input(hex.substr(i, 2));
            input >> std::hex >> value;

            if (input.fail()) {
                throw std::runtime_error("Invalid hexadecimal value.");
            }

            result.push_back(static_cast<unsigned char>(value));
        }

        return result;
    }

    std::string toHex(const std::string &value) {
        std::ostringstream result;
        result << std::hex << std::setfill('0');

        for (unsigned char byte: value) {
            result << std::setw(2) << static_cast<int>(byte);
        }

        return result.str();
    }

    std::string fromHexString(const std::string &hex) {
        const Digest bytes = fromHex(hex);

        return std::string(
            bytes.begin(),
            bytes.end()
        );
    }

    std::string calculateMerkleRoot(const Inventory &inventory) {
        std::vector<Digest> level;

        for (const auto &[path, hash]: inventory) {
            Digest leaf;

            // Domain separation: 0x00 identifies a leaf.
            leaf.push_back(0x00);

            leaf.insert(
                leaf.end(),
                path.begin(),
                path.end()
            );

            leaf.push_back(0x00);

            const Digest fileHash = fromHex(hash);

            leaf.insert(
                leaf.end(),
                fileHash.begin(),
                fileHash.end()
            );

            const std::string leafHash = sha256(leaf);
            level.push_back(fromHex(leafHash));
        }

        if (level.empty()) {
            return sha256({});
        }

        while (level.size() > 1) {
            if (level.size() % 2 != 0) {
                level.push_back(level.back());
            }

            std::vector<Digest> next;

            for (std::size_t i = 0; i < level.size(); i += 2) {
                Digest parent;

                // Domain separation: 0x01 identifies a parent.
                parent.push_back(0x01);

                parent.insert(
                    parent.end(),
                    level[i].begin(),
                    level[i].end()
                );

                parent.insert(
                    parent.end(),
                    level[i + 1].begin(),
                    level[i + 1].end()
                );

                next.push_back(fromHex(sha256(parent)));
            }

            level = std::move(next);
        }

        std::ostringstream result;
        result << std::hex << std::setfill('0');

        for (unsigned char byte: level.front()) {
            result << std::setw(2) << static_cast<int>(byte);
        }

        return result.str();
    }

    void writeManifest(
        const fs::path &manifestPath,
        const Inventory &inventory
    ) {
        const fs::path temporary = manifestPath.string() + ".tmp";

        std::ofstream output(temporary, std::ios::trunc);

        if (!output) {
            throw std::runtime_error(
                "Cannot create manifest: " + temporary.string()
            );
        }

        output << kManifestHeader << '\n';
        output << "ROOT " << calculateMerkleRoot(inventory) << '\n';
        output << "COUNT " << inventory.size() << '\n';

        for (const auto &[path, hash]: inventory) {
            output << hash << ' ' << toHex(path) << '\n';
        }

        output.close();

        if (!output) {
            throw std::runtime_error("Failed to write manifest.");
        }

        fs::rename(temporary, manifestPath);
    }

    Inventory readManifest(
        const fs::path &manifestPath,
        std::string &expectedRoot
    ) {
        std::ifstream input(manifestPath);

        if (!input) {
            throw std::runtime_error(
                "Reference manifest not found: " +
                manifestPath.string()
            );
        }

        std::string line;

        if (!std::getline(input, line) || line != kManifestHeader) {
            throw std::runtime_error("Invalid manifest header.");
        }

        if (!std::getline(input, line) || line.rfind("ROOT ", 0) != 0) {
            throw std::runtime_error("Missing manifest root.");
        }

        expectedRoot = line.substr(5);

        if (expectedRoot.size() != CC_SHA256_DIGEST_LENGTH * 2) {
            throw std::runtime_error("Invalid manifest root length.");
        }

        if (!std::getline(input, line) || line.rfind("COUNT ", 0) != 0) {
            throw std::runtime_error("Missing manifest file count.");
        }

        const std::size_t expectedCount =
                static_cast<std::size_t>(std::stoull(line.substr(6)));

        Inventory inventory;

        while (std::getline(input, line)) {
            if (line.empty()) {
                continue;
            }

            const std::size_t separator = line.find(' ');

            if (separator == std::string::npos) {
                throw std::runtime_error("Invalid manifest entry.");
            }

            const std::string hash = line.substr(0, separator);
            const std::string pathHex = line.substr(separator + 1);

            if (hash.size() != CC_SHA256_DIGEST_LENGTH * 2) {
                throw std::runtime_error("Invalid file hash.");
            }

            const std::string path = fromHexString(pathHex);
            const fs::path relative(path);

            if (relative.empty() ||
                relative.is_absolute() ||
                relative.has_root_path()) {
                throw std::runtime_error("Unsafe manifest path.");
            }

            for (const auto &part: relative) {
                if (part == ".." || part == ".") {
                    throw std::runtime_error("Unsafe manifest path.");
                }
            }

            if (!inventory.emplace(path, hash).second) {
                throw std::runtime_error("Duplicate manifest path.");
            }
        }

        if (inventory.size() != expectedCount) {
            throw std::runtime_error("Manifest file count mismatch.");
        }

        return inventory;
    }

    bool insideRoot(const fs::path &root, const fs::path &candidate) {
        auto rootIt = root.begin();
        auto candidateIt = candidate.begin();

        for (; rootIt != root.end(); ++rootIt, ++candidateIt) {
            if (candidateIt == candidate.end() ||
                *rootIt != *candidateIt) {
                return false;
            }
        }

        return true;
    }

    bool generate(
        const fs::path &root,
        const fs::path &manifest
    ) {
        const Inventory inventory = collect(root);

        fs::create_directories(manifest.parent_path());

        writeManifest(manifest, inventory);

        std::cout << "\nKIESELIDE INTEGRITY MANIFEST\n";
        std::cout << "============================\n";
        std::cout << "Files recorded : " << inventory.size() << '\n';
        std::cout << "Merkle root    : "
                << calculateMerkleRoot(inventory) << '\n';
        std::cout << "Manifest       : " << manifest << '\n';
        std::cout << "\nManifest generated successfully.\n";

        return true;
    }

    bool verify(
        const fs::path &root,
        const fs::path &manifestPath
    ) {
        std::string expectedRoot;
        const Inventory expected = readManifest(
            manifestPath,
            expectedRoot
        );

        const Inventory actual = collect(root);

        std::size_t modified = 0;
        std::size_t missing = 0;
        std::size_t unexpected = 0;

        for (const auto &[path, hash]: expected) {
            const auto found = actual.find(path);

            if (found == actual.end()) {
                std::cout << "[MISSING]  " << path << '\n';
                ++missing;
            } else if (found->second != hash) {
                std::cout << "[MODIFIED] " << path << '\n';
                ++modified;
            } else {
                std::cout << "[PASS]     " << path << '\n';
            }
        }

        for (const auto &[path, hash]: actual) {
            if (expected.find(path) == expected.end()) {
                std::cout << "[NEW]      " << path << '\n';
                ++unexpected;
            }
        }

        const std::string actualRoot = calculateMerkleRoot(actual);

        std::cout << "\n================================\n";
        std::cout << "Expected files : " << expected.size() << '\n';
        std::cout << "Actual files   : " << actual.size() << '\n';
        std::cout << "Modified       : " << modified << '\n';
        std::cout << "Missing        : " << missing << '\n';
        std::cout << "Unexpected     : " << unexpected << '\n';

        std::cout << "\nExpected root  : " << expectedRoot << '\n';
        std::cout << "Actual root    : " << actualRoot << '\n';

        const bool passed =
                modified == 0 &&
                missing == 0 &&
                unexpected == 0 &&
                actualRoot == expectedRoot;

        if (passed) {
            std::cout << "\n[SECURE] PROJECT INTEGRITY VERIFIED.\n";
        } else {
            std::cout << "\n[ALERT] PROJECT INTEGRITY VERIFICATION FAILED.\n";
        }

        return passed;
    }
} // namespace ProjectIntegrity

int main(int argc, char *argv[]) {
    try {
        if (argc != 4) {
            std::cerr
                    << "Usage:\n"
                    << "  KieselIntegrity generate <project-root> <manifest>\n"
                    << "  KieselIntegrity verify   <project-root> <manifest>\n";

            return 2;
        }

        const std::string action = argv[1];

        const fs::path root = fs::canonical(argv[2]);
        const fs::path manifest =
                fs::absolute(argv[3]).lexically_normal();

        if (!fs::is_directory(root)) {
            throw std::runtime_error("Project root is not a directory.");
        }

        if (ProjectIntegrity::insideRoot(root, manifest)) {
            throw std::runtime_error(
                "Manifest must be stored outside the project root."
            );
        }

        if (action == "generate") {
            ProjectIntegrity::generate(root, manifest);
            return 0;
        }

        if (action == "verify") {
            return ProjectIntegrity::verify(root, manifest) ? 0 : 1;
        }

        std::cerr << "Unknown action: " << action << '\n';
        return 2;
    } catch (const std::exception &error) {
        std::cerr << "[FATAL] " << error.what() << '\n';
        return 2;
    }
}
