#include "kiesel/quartz/MacrostepAssignmentAnalyzer.hpp"

#include <algorithm>
#include <utility>

namespace kiesel::quartz {
    MacrostepAssignmentAnalyzer::MacrostepAssignmentAnalyzer(core::CompilationContext &context)
        : context(context) {
    }

    // ============================================================
    // ENTRY POINT
    // ============================================================

    bool MacrostepAssignmentAnalyzer::analyze(const ast::Program &program) {
        reportedDiagnostics.clear();

        for (const auto &module: program.modules) {
            if (module) {
                analyzeModule(*module);
            }
        }

        return !context.hasErrors();
    }

    // ============================================================
    // MODULE ANALYSIS
    // ============================================================

    void MacrostepAssignmentAnalyzer::analyzeModule(const ast::ModuleDeclaration &module) {
        if (!module.body) {
            return;
        }

        PathStates states;
        states.emplace_back();

        analyzeStatement(*module.body, states);
    }

    // ============================================================
    // STATEMENT ANALYSIS
    // ============================================================

    void MacrostepAssignmentAnalyzer::analyzeStatement(const ast::Statement &statement,
                                                       PathStates &states) {
        if (const auto *block = dynamic_cast<const ast::BlockStatement *>(&statement)) {
            for (const auto &child: block->statements) {
                if (child) {
                    analyzeStatement(*child, states);
                }
            }

            return;
        }

        if (const auto *assignment = dynamic_cast<const ast::AssignmentStatement *>(&statement)) {
            analyzeAssignment(*assignment, states);
            return;
        }

        if (const auto *conditional = dynamic_cast<const ast::IfStatement *>(&statement)) {
            analyzeConditional(*conditional, states);
            return;
        }

        if (const auto *loop = dynamic_cast<const ast::LoopStatement *>(&statement)) {
            // Every loop iteration starts with fresh history.
            states.clear();
            states.emplace_back();

            if (loop->body) {
                analyzeStatement(*loop->body, states);
            }

            // The loop repeats indefinitely. Its next iteration
            // starts with another fresh state.
            states.clear();

            return;
        }

        if (dynamic_cast<const ast::PauseStatement *>(&statement)) {
            // A pause begins a new macrostep.
            // Reset all assignment and dependency history.

            for (auto &state: states) {
                state.assignments.clear();
                state.dependencies.clear();
                state.nextAssignments.clear();
            }

            return;
        }

        if (const auto *assignment =
                dynamic_cast<const ast::NextAssignmentStatement *>(&statement)) {
            analyzeNextAssignment(*assignment, states);
            return;
        }

        // VariableDeclaration requires no assignment tracking.
    }

    // ============================================================
    // ORDINARY ASSIGNMENTS
    // ============================================================

    void MacrostepAssignmentAnalyzer::analyzeAssignment(const ast::AssignmentStatement &assignment,
                                                        PathStates &states) {
        const std::string &target = assignment.target;
        const auto currentLocation = assignment.getRange().begin;

        std::vector<std::string> identifiers;

        collectIdentifiers(assignment.value.get(), identifiers);

        for (auto &state: states) {
            // ----------------------------------------------------
            // Rule 1: A variable cannot be assigned twice in one
            // macrostep.
            // ----------------------------------------------------

            const auto previous = state.assignments.find(target);

            if (previous != state.assignments.end()) {
                reportDuplicateAssignment(target, currentLocation, previous->second);
            } else {
                state.assignments.emplace(target, currentLocation);
            }

            // ----------------------------------------------------
            // Rule 2: An assignment must not introduce a circular
            // dependency within the current macrostep.
            //
            // For target = source:
            // source -> target
            // ----------------------------------------------------

            for (const auto &source: identifiers) {
                // Check whether target already depends on source.
                // If so, adding source -> target creates a cycle.
                if (source == target) {
                    continue;
                }

                if (hasDependencyPath(state.dependencies, target, source)) {
                    reportCircularDependency(source, target, currentLocation);

                    continue;
                }

                // No cycle: record the dependency.

                state.dependencies[source][target] = currentLocation;
            }
        }

        removeDuplicateStates(states);
    }

    void MacrostepAssignmentAnalyzer::analyzeNextAssignment(
        const ast::NextAssignmentStatement &assignment,
        PathStates &states
    ) {
        const std::string &target = assignment.target;
        const auto currentLocation = assignment.getRange().begin;

        for (auto &state: states) {
            const auto previous = state.nextAssignments.find(target);

            if (previous != state.nextAssignments.end()) {
                DiagnosticKey key{
                    "E0303", target, "", currentLocation.sourceId,
                    currentLocation.offset
                };

                if (reportedDiagnostics.insert(key).second) {
                    auto &diagnostics = context.getDiagnostics();

                    diagnostics.error(
                        "E0303",
                        "Variable '" + target +
                        "' already has a next assignment in this macrostep.",
                        currentLocation
                    );

                    diagnostics.addLabel(
                        diagnostics.getDiagnostics().size() - 1,
                        {previous->second, previous->second},
                        "Previous next assignment is here."
                    );
                }
            } else {
                state.nextAssignments.emplace(target, currentLocation);
            }
        }

        removeDuplicateStates(states);
    }

    // ============================================================
    // CONDITIONAL ANALYSIS
    // ============================================================

    void MacrostepAssignmentAnalyzer::analyzeConditional(const ast::IfStatement &conditional,
                                                         PathStates &states) {
        PathStates thenStates = states;
        PathStates elseStates = states;

        if (conditional.thenBlock) {
            analyzeStatement(*conditional.thenBlock, thenStates);
        }

        if (conditional.elseBlock) {
            analyzeStatement(*conditional.elseBlock, elseStates);
        }

        // If there is no else branch, elseStates represents
        // the path where the condition is false.

        states.clear();

        states.insert(states.end(), thenStates.begin(), thenStates.end());

        states.insert(states.end(), elseStates.begin(), elseStates.end());

        removeDuplicateStates(states);
    }

    // ============================================================
    // EXPRESSION IDENTIFIER COLLECTION
    // ============================================================

    void MacrostepAssignmentAnalyzer::collectIdentifiers(const ast::Expression *expression,
                                                         std::vector<std::string> &identifiers) const {
        if (!expression) {
            return;
        }

        if (const auto *identifier = dynamic_cast<const ast::IdentifierExpression *>(expression)) {
            identifiers.push_back(identifier->name);
            return;
        }

        if (const auto *unary = dynamic_cast<const ast::UnaryExpression *>(expression)) {
            collectIdentifiers(unary->operand.get(), identifiers);
            return;
        }

        if (const auto *binary = dynamic_cast<const ast::BinaryExpression *>(expression)) {
            collectIdentifiers(binary->left.get(), identifiers);
            collectIdentifiers(binary->right.get(), identifiers);
        }

        // IntegerExpression contains no identifiers.
    }

    // ============================================================
    // DEPENDENCY GRAPH SEARCH
    // ============================================================

    bool MacrostepAssignmentAnalyzer::hasDependencyPath(const DependencyMap &dependencies,
                                                        const std::string &from,
                                                        const std::string &to) const {
        std::vector<std::string> pending;
        std::unordered_map<std::string, bool> visited;

        pending.push_back(from);

        while (!pending.empty()) {
            std::string current = std::move(pending.back());
            pending.pop_back();

            if (current == to) {
                return true;
            }

            if (visited[current]) {
                continue;
            }

            visited[current] = true;

            const auto iterator = dependencies.find(current);

            if (iterator == dependencies.end()) {
                continue;
            }

            for (const auto &[next, location]: iterator->second) {
                (void) location;
                pending.push_back(next);
            }
        }

        return false;
    }

    // ============================================================
    // DIAGNOSTICS
    // ============================================================

    void MacrostepAssignmentAnalyzer::reportDuplicateAssignment(const std::string &name,
                                                                core::SourceLocation current,
                                                                core::SourceLocation previous) {
        DiagnosticKey key{"E0301", name, "", current.sourceId, current.offset};

        if (!reportedDiagnostics.insert(key).second) {
            return;
        }

        auto &diagnostics = context.getDiagnostics();

        diagnostics.error("E0301",
                          "Variable '" + name + "' has already been assigned in this macrostep.",
                          current);

        diagnostics.addLabel(diagnostics.getDiagnostics().size() - 1,
                             {previous, previous},
                             "Previous assignment is here.");
    }

    void MacrostepAssignmentAnalyzer::reportCircularDependency(const std::string &source,
                                                               const std::string &target,
                                                               core::SourceLocation location) {
        DiagnosticKey key{"E0302", target, source, location.sourceId, location.offset};

        if (!reportedDiagnostics.insert(key).second) {
            return;
        }

        auto &diagnostics = context.getDiagnostics();

        diagnostics.error("E0302",
                          "Assignment to '" + target + "' creates a circular dependency through '"
                          + source + "' in this macrostep.",
                          location);
    }

    // ============================================================
    // PATH STATE DEDUPLICATION
    // ============================================================

    void MacrostepAssignmentAnalyzer::removeDuplicateStates(PathStates &states) {
        const auto sameAssignments = [](const AssignmentMap &left,
                                        const AssignmentMap &right) {
            if (left.size() != right.size()) {
                return false;
            }

            for (const auto &[name, location]: left) {
                const auto iterator = right.find(name);

                if (iterator == right.end()) {
                    return false;
                }

                if (location.sourceId != iterator->second.sourceId ||
                    location.offset != iterator->second.offset) {
                    return false;
                }
            }

            return true;
        };

        const auto sameNextAssignments = sameAssignments;

        const auto sameDependencies = [](const DependencyMap &left, const DependencyMap &right) {
            if (left.size() != right.size()) {
                return false;
            }

            for (const auto &[source, targets]: left) {
                const auto iterator = right.find(source);

                if (iterator == right.end()) {
                    return false;
                }

                if (targets.size() != iterator->second.size()) {
                    return false;
                }

                for (const auto &[target, location]: targets) {
                    const auto targetIterator = iterator->second.find(target);

                    if (targetIterator == iterator->second.end()) {
                        return false;
                    }

                    if (location.sourceId != targetIterator->second.sourceId
                        || location.offset != targetIterator->second.offset) {
                        return false;
                    }
                }
            }

            return true;
        };

        PathStates uniqueStates;

        for (auto &state: states) {
            const bool alreadyExists =
                    std::any_of(
                        uniqueStates.begin(),
                        uniqueStates.end(),
                        [&](const PathState &existing) {
                            return sameAssignments(existing.assignments, state.assignments) &&
                                   sameNextAssignments(
                                       existing.nextAssignments,
                                       state.nextAssignments
                                   ) &&
                                   sameDependencies(existing.dependencies, state.dependencies);
                        }
                    );

            if (!alreadyExists) {
                uniqueStates.push_back(std::move(state));
            }
        }

        states = std::move(uniqueStates);
    }
} // namespace kiesel::quartz
