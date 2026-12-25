#pragma once

#include "kiesel/core/SourceManager.hpp"
#include "kiesel/diagnostics/DiagnosticEngine.hpp"

namespace kiesel::core {
    class CompilationContext {
    public:
        CompilationContext();

        CompilationContext(const CompilationContext &) = delete;

        CompilationContext &operator=(const CompilationContext &) = delete;

        CompilationContext(CompilationContext &&) = delete;

        CompilationContext &operator=(CompilationContext &&) = delete;

        SourceManager &getSourceManager() noexcept;

        const SourceManager &getSourceManager() const noexcept;

        diagnostics::DiagnosticEngine &getDiagnostics() noexcept;

        const diagnostics::DiagnosticEngine &getDiagnostics() const noexcept;

        bool hasErrors() const noexcept;

        void resetDiagnostics() noexcept;

    private:
        // Declaration order matters.
        // DiagnosticEngine references SourceManager.
        SourceManager sourceManager;

        diagnostics::DiagnosticEngine diagnostics;
    };
} // namespace kiesel::core
