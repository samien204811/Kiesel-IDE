//
// Created by Samien Shrestha on 31/12/2026.
//


#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {
    struct TestResult {
        std::string name;
        bool passed;
        int exitCode;
    };

    std::string quotePath(const std::filesystem::path &path) {
        std::string result = "\"";

        for (char ch: path.string()) {
            if (ch == '"') {
                result += "\\\"";
            } else {
                result += ch;
            }
        }

        result += "\"";
        return result;
    }

    TestResult runTest(
        const std::filesystem::path &directory,
        const std::string &name
    ) {
        const auto executable = directory / name;

        if (!std::filesystem::exists(executable)) {
            return {name, false, -1};
        }

        const std::string command = quotePath(executable);
        const int result = std::system(command.c_str());

        return {
            name,
            result == 0,
            result
        };
    }
} // namespace

int main(int argc, char *argv[]) {
    namespace fs = std::filesystem;

    const fs::path executablePath = fs::absolute(argv[0]);
    const fs::path testDirectory = executablePath.parent_path();

    const std::vector<std::string> testNames = {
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

    std::vector<TestResult> results;
    results.reserve(testNames.size());

    std::cout << "\n========================================\n";
    std::cout << "       KIESELIDE MQrz MASTER TEST\n";
    std::cout << "========================================\n";

    for (const auto &name: testNames) {
        std::cout << "\n[RUNNING] " << name << '\n';
        std::cout.flush();

        results.push_back(runTest(testDirectory, name));

        const auto &result = results.back();

        std::cout << (result.passed ? "[PASSED] " : "[FAILED] ")
                << result.name << '\n';
    }

    size_t passed = 0;
    size_t failed = 0;

    std::cout << "\n========================================\n";
    std::cout << "             TEST SUMMARY\n";
    std::cout << "========================================\n";

    for (const auto &result: results) {
        std::cout << (result.passed ? "[PASS] " : "[FAIL] ")
                << result.name << '\n';
        std::cout.flush();

        if (result.passed) {
            ++passed;
        } else {
            ++failed;
        }
    }

    std::cout << "\nTotal tests : " << results.size() << '\n';
    std::cout << "Passed      : " << passed << '\n';
    std::cout << "Failed      : " << failed << '\n';

    if (failed == 0) {
        std::cout << "\nALL MQrz MASTER TESTS PASSED.\n";
        return EXIT_SUCCESS;
    }

    std::cout << "\nMQrz MASTER TEST FAILED.\n";
    return EXIT_FAILURE;
}
