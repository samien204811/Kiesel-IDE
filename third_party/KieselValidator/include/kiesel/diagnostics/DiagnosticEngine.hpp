#pragma once

#include "kiesel/core/SourceManager.hpp"
#include "kiesel/diagnostics/Diagnostic.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace kiesel::diagnostics {
    class DiagnosticEngine {
    public:
        explicit DiagnosticEngine(const core::SourceManager &sourceManager);

        void report(Diagnostic diagnostic);

        void error(std::string code, std::string message, core::SourceLocation location);

        void warning(std::string code, std::string message, core::SourceLocation location);

        void note(std::string message, core::SourceLocation location);

        void addLabel(std::size_t diagnosticIndex, core::SourceRange range, std::string message);

        void addNote(std::size_t diagnosticIndex, std::string message);

        void addSuggestion(std::size_t diagnosticIndex, std::string suggestion);

        std::size_t getErrorCount() const noexcept;

        std::size_t getWarningCount() const noexcept;

        bool hasErrors() const noexcept;

        const std::vector<Diagnostic> &getDiagnostics() const noexcept;

        void clear() noexcept;

        std::string format(const Diagnostic &diagnostic) const;

        std::string formatAll() const;

    private:
        const core::SourceManager &sourceManager;

        std::vector<Diagnostic> diagnostics;

        std::size_t errorCount = 0;
        std::size_t warningCount = 0;

        static std::string severityName(Severity severity);

        std::string formatLocation(const core::SourceLocation &location) const;

        std::string formatSourceSnippet(const Diagnostic &diagnostic) const;
    };
} // namespace kiesel::diagnostics
