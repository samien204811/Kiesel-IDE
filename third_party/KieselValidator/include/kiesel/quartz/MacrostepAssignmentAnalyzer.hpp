#pragma once

#include "kiesel/core/CompilationContext.hpp"
#include "kiesel/quartz/ast/AST.hpp"

#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace kiesel::quartz {
    class MacrostepAssignmentAnalyzer {
    public:
        explicit MacrostepAssignmentAnalyzer(
            core::CompilationContext &context
        );

        bool analyze(const ast::Program &program);

    private:
        using AssignmentMap =
        std::unordered_map<std::string, core::SourceLocation>;

        using DependencyMap =
        std::unordered_map<
            std::string,
            std::unordered_map<std::string, core::SourceLocation>
        >;

        struct PathState {
            AssignmentMap assignments;
            DependencyMap dependencies;
            AssignmentMap nextAssignments;
        };

        using PathStates = std::vector<PathState>;

        using DiagnosticKey = std::tuple<
            std::string,
            std::string,
            std::string,
            core::SourceId,
            std::uint32_t
        >;

        std::set<DiagnosticKey> reportedDiagnostics;

        core::CompilationContext &context;

        void analyzeModule(const ast::ModuleDeclaration &module);

        void analyzeStatement(
            const ast::Statement &statement,
            PathStates &states
        );

        void analyzeAssignment(
            const ast::AssignmentStatement &assignment,
            PathStates &states
        );

        void analyzeConditional(
            const ast::IfStatement &conditional,
            PathStates &states
        );

        void collectIdentifiers(
            const ast::Expression *expression,
            std::vector<std::string> &identifiers
        ) const;

        bool hasDependencyPath(
            const DependencyMap &dependencies,
            const std::string &from,
            const std::string &to
        ) const;

        void reportDuplicateAssignment(
            const std::string &name,
            core::SourceLocation current,
            core::SourceLocation previous
        );

        void reportCircularDependency(
            const std::string &source,
            const std::string &target,
            core::SourceLocation location
        );

        void removeDuplicateStates(PathStates &states);

        void analyzeNextAssignment(
            const ast::NextAssignmentStatement &assignment,
            PathStates &states
        );
    };
} // namespace kiesel::quartz
