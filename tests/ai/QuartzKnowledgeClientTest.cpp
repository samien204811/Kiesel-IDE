#include "ai/QuartzKnowledgeClient.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>

using kiesel::ai::KnowledgeOptions;
using kiesel::ai::QuartzKnowledgeClient;

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

}

int main() {
    const auto temporary = std::filesystem::temp_directory_path() /
        ("kiesel-knowledge-test-" + std::to_string(getpid()) + ".py");

    {
        std::ofstream script(temporary);

        script << R"PY(
import json
import sys

assert sys.argv[1] == "weakest preconditions and Hoare calculus"
assert sys.argv[2] == "--model"
assert sys.argv[3] == "nomic-embed-text:latest"
assert sys.argv[4] == "--top-k"
assert sys.argv[5] == "8"
assert sys.argv[6] == "--json"

print(json.dumps([{
    "source": "PA-02-MiniC-8.pdf",
    "page_start": 4,
    "page_end": 4,
    "content": "Weakest preconditions and Hoare calculus.",
    "rrf_score": 0.031258
}]))
)PY";
    }

    KnowledgeOptions options;
    options.pythonExecutable = "/usr/bin/python3";
    options.scriptPath = temporary;
    options.query = "weakest preconditions and Hoare calculus";

    const auto result = QuartzKnowledgeClient{}.retrieve(options);

    std::filesystem::remove(temporary);

    require(result.success, "Valid retrieval JSON should succeed");
    require(result.passages.size() == 1, "One passage should be returned");
    require(
        result.passages[0].source == "PA-02-MiniC-8.pdf",
        "PDF source should be parsed"
    );
    require(
        result.passages[0].pageStart == 4 &&
        result.passages[0].pageEnd == 4,
        "Page references should be parsed"
    );
    require(
        result.passages[0].content ==
            "Weakest preconditions and Hoare calculus.",
        "Passage content should be preserved"
    );

    std::cout << "[PASS] Quartz knowledge retrieval client\n";
    return EXIT_SUCCESS;
}
