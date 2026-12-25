#include "kiesel/diagnostics/DiagnosticEngine.hpp"

#include <sstream>
#include <stdexcept>
#include <utility>

namespace kiesel::diagnostics {
    DiagnosticEngine::DiagnosticEngine(const core::SourceManager &manager)
        : sourceManager(manager) {
    }

    void DiagnosticEngine::report(Diagnostic diagnostic) {
        switch (diagnostic.severity) {
            case Severity::Error:
                ++errorCount;
                break;

            case Severity::Warning:
                ++warningCount;
                break;

            case Severity::Note:
            case Severity::Information:
                break;
        }

        diagnostics.push_back(std::move(diagnostic));
    }

    void DiagnosticEngine::error(std::string code, std::string message, core::SourceLocation location) {
        Diagnostic diagnostic;

        diagnostic.severity = Severity::Error;
        diagnostic.code = std::move(code);
        diagnostic.message = std::move(message);
        diagnostic.location = location;

        report(std::move(diagnostic));
    }

    void DiagnosticEngine::warning(std::string code, std::string message, core::SourceLocation location) {
        Diagnostic diagnostic;

        diagnostic.severity = Severity::Warning;
        diagnostic.code = std::move(code);
        diagnostic.message = std::move(message);
        diagnostic.location = location;

        report(std::move(diagnostic));
    }

    void DiagnosticEngine::note(std::string message, core::SourceLocation location) {
        Diagnostic diagnostic;

        diagnostic.severity = Severity::Note;
        diagnostic.message = std::move(message);
        diagnostic.location = location;

        report(std::move(diagnostic));
    }

    void DiagnosticEngine::addLabel(std::size_t diagnosticIndex,
                                    core::SourceRange range,
                                    std::string message) {
        if (diagnosticIndex >= diagnostics.size()) {
            throw std::out_of_range("Invalid diagnostic index.");
        }

        diagnostics[diagnosticIndex].labels.push_back({range, std::move(message)});
    }

    void DiagnosticEngine::addNote(std::size_t diagnosticIndex, std::string message) {
        if (diagnosticIndex >= diagnostics.size()) {
            throw std::out_of_range("Invalid diagnostic index.");
        }

        diagnostics[diagnosticIndex].notes.push_back(std::move(message));
    }

    void DiagnosticEngine::addSuggestion(std::size_t diagnosticIndex, std::string suggestion) {
        if (diagnosticIndex >= diagnostics.size()) {
            throw std::out_of_range("Invalid diagnostic index.");
        }

        diagnostics[diagnosticIndex].suggestions.push_back(std::move(suggestion));
    }

    std::size_t DiagnosticEngine::getErrorCount() const noexcept {
        return errorCount;
    }

    std::size_t DiagnosticEngine::getWarningCount() const noexcept {
        return warningCount;
    }

    bool DiagnosticEngine::hasErrors() const noexcept {
        return errorCount > 0;
    }

    const std::vector<Diagnostic> &DiagnosticEngine::getDiagnostics() const noexcept {
        return diagnostics;
    }

    void DiagnosticEngine::clear() noexcept {
        diagnostics.clear();
        errorCount = 0;
        warningCount = 0;
    }

    std::string DiagnosticEngine::severityName(Severity severity) {
        switch (severity) {
            case Severity::Error:
                return "error";

            case Severity::Warning:
                return "warning";

            case Severity::Note:
                return "note";

            case Severity::Information:
                return "info";
        }

        return "unknown";
    }

    std::string DiagnosticEngine::formatLocation(const core::SourceLocation &location) const {
        if (!location.isValid() || location.sourceId >= sourceManager.getSourceCount()) {
            return "<unknown>";
        }

        return sourceManager.getFilename(location.sourceId) + ":" + std::to_string(location.line) + ":"
               + std::to_string(location.column);
    }

    std::string DiagnosticEngine::formatSourceSnippet(const Diagnostic &diagnostic) const {
        const auto &location = diagnostic.location;

        if (!location.isValid() || location.sourceId >= sourceManager.getSourceCount()) {
            return {};
        }

        try {
            const std::string_view sourceLine = sourceManager.getLine(location);

            const std::string lineNumber = std::to_string(location.line);

            const std::size_t lineWidth = lineNumber.size();

            std::ostringstream output;

            output << "\n"
                    << " " << lineNumber << " | " << sourceLine << "\n";

            output << " " << std::string(lineWidth, ' ') << " | ";

            const std::size_t byteColumn = location.column > 0 ? location.column - 1 : 0;

            const std::size_t safeColumn = byteColumn > sourceLine.size()
                                               ? sourceLine.size()
                                               : byteColumn;

            // Account for tab characters when positioning the caret.
            std::size_t visualColumn = 0;

            for (std::size_t i = 0; i < safeColumn; ++i) {
                if (sourceLine[i] == '\t') {
                    visualColumn += 4 - (visualColumn % 4);
                } else {
                    ++visualColumn;
                }
            }

            output << std::string(visualColumn, ' ') << "^";

            output << "\n";

            return output.str();
        } catch (const std::exception &) {
            // Never fabricate a source location.
            return {};
        }
    }

    std::string DiagnosticEngine::format(const Diagnostic &diagnostic) const {
        std::ostringstream output;

        if (diagnostic.location.isValid()) {
            output << formatLocation(diagnostic.location);
        }

        if (diagnostic.location.isValid()) {
            output << ": ";
        }

        output << severityName(diagnostic.severity);

        if (!diagnostic.code.empty()) {
            output << "[" << diagnostic.code << "]";
        }

        output << ": " << diagnostic.message;

        output << formatSourceSnippet(diagnostic);

        for (const auto &label: diagnostic.labels) {
            if (!label.message.empty()) {
                output << "\n  = " << label.message;
            }
        }

        for (const auto &noteMessage: diagnostic.notes) {
            output << "\n  note: " << noteMessage;
        }

        for (const auto &suggestion: diagnostic.suggestions) {
            output << "\n  help: " << suggestion;
        }

        return output.str();
    }

    std::string DiagnosticEngine::formatAll() const {
        std::ostringstream output;

        for (std::size_t i = 0; i < diagnostics.size(); ++i) {
            if (i > 0) {
                output << "\n\n";
            }

            output << format(diagnostics[i]);
        }

        if (!diagnostics.empty()) {
            output << "\n\n";
        }

        output << "Compilation finished: " << errorCount << " error(s), " << warningCount
                << " warning(s).";

        return output.str();
    }
} // namespace kiesel::diagnostics
