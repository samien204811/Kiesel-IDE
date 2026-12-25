#include "kiesel/core/CompilationContext.hpp"

namespace kiesel::core {
    CompilationContext::CompilationContext()
        : sourceManager()
          , diagnostics(sourceManager) {
    }

    SourceManager &CompilationContext::getSourceManager() noexcept {
        return sourceManager;
    }

    const SourceManager &CompilationContext::getSourceManager() const noexcept {
        return sourceManager;
    }

    diagnostics::DiagnosticEngine &CompilationContext::getDiagnostics() noexcept {
        return diagnostics;
    }

    const diagnostics::DiagnosticEngine &CompilationContext::getDiagnostics() const noexcept {
        return diagnostics;
    }

    bool CompilationContext::hasErrors() const noexcept {
        return diagnostics.hasErrors();
    }

    void CompilationContext::resetDiagnostics() noexcept {
        diagnostics.clear();
    }
} // namespace kiesel::core
