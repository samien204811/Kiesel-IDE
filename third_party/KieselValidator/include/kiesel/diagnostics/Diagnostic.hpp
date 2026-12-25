#pragma once

#include "kiesel/core/SourceLocation.hpp"

#include <string>
#include <vector>

namespace kiesel::diagnostics {
    enum class Severity { Error, Warning, Note, Information };

    struct DiagnosticLabel {
        core::SourceRange range;
        std::string message;
    };

    struct Diagnostic {
        Severity severity = Severity::Error;

        // Example: E0021, W0004
        std::string code;

        std::string message;

        core::SourceLocation location;

        std::vector<DiagnosticLabel> labels;

        std::vector<std::string> notes;

        std::vector<std::string> suggestions;
    };
} // namespace kiesel::diagnostics
