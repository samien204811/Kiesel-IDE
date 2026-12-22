#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace kiesel::sim {
    using Value = std::variant<bool, std::int64_t>;

    struct Variable {
        std::string name;
        std::string type; // "bool" or "int"
        std::string storage; // "memorized", "label", etc.
        std::string section; // "input", "output", "local"
    };

    struct State {
        std::map<std::string, Value> values;
    };

    struct Frame {
        std::size_t step = 0;
        State state;

        // Variables whose values changed during this transition.
        std::vector<std::string> changedVariables;

        // Conditions responsible for the changes visible in this frame.
        std::vector<std::string> transitionGuards;
    };

    struct Result {
        bool success = false;
        std::string systemName;
        std::string error;
        std::vector<std::string> warnings;
        std::vector<Variable> variables;
        std::vector<Frame> trace;
    };

    class AIFSSimulator {
    public:
        // Executes the subset of AIFS currently supported by Kiesel.
        // The returned trace includes frame 0 (the initialized state).
        static Result run(const std::filesystem::path &aifsFile, std::size_t maxSteps);
    };

    std::string valueToString(const Value &value);

    std::string formatTrace(const Result &result);
} // namespace kiesel::sim
