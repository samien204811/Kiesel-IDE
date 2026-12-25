#include "kiesel/quartz/SemanticAnalyzer.hpp"
#include "kiesel/quartz/MacrostepAssignmentAnalyzer.hpp"

#include <utility>
#include <vector>

namespace kiesel::quartz {
    SemanticAnalyzer::SemanticAnalyzer(
        core::CompilationContext &context
    )
        : context(context) {
    }

    // ============================================================
    // ENTRY POINT
    // ============================================================

    bool SemanticAnalyzer::analyze(ast::Program &program) {
        modules.clear();
        moduleSymbols.clear();
        parallelPeers.clear();
        symbols.clear();
        symbolTable.clear();

        currentModule = nullptr;
        currentModuleName.clear();

        // --------------------------------------------------------
        // Pass 1: Register and validate all module names.
        // --------------------------------------------------------

        for (auto &module: program.modules) {
            if (!module) {
                continue;
            }

            validateModuleName(*module);
        }

        // --------------------------------------------------------
        // Pass 2: Collect declarations from every module.
        //
        // This must happen before resolving references because
        // a module may reference a variable declared in a peer.
        // --------------------------------------------------------

        for (auto &module: program.modules) {
            if (!module) {
                continue;
            }

            collectModuleDeclarations(*module);
        }

        // --------------------------------------------------------
        // Pass 3: Build parallel composition relationships.
        // --------------------------------------------------------

        buildParallelPeerMap(program);

        // --------------------------------------------------------
        // Pass 4: Analyze statements and resolve identifiers.
        // --------------------------------------------------------

        for (auto &module: program.modules) {
            if (!module) {
                continue;
            }

            analyzeModule(*module);
        }

        // --------------------------------------------------------
        // Pass 5: Existing macrostep assignment analysis.
        // --------------------------------------------------------

        MacrostepAssignmentAnalyzer macrostepAnalyzer(context);
        macrostepAnalyzer.analyze(program);

        return !context.hasErrors();
    }

    // ============================================================
    // MODULE VALIDATION
    // ============================================================

    void SemanticAnalyzer::validateModuleName(
        const ast::ModuleDeclaration &module
    ) {
        const std::string &name = module.name;

        const auto [iterator, inserted] =
                modules.emplace(name, module.getRange().begin);

        if (!inserted) {
            auto &diagnostics = context.getDiagnostics();

            diagnostics.error(
                "E0203",
                "Module '" + name + "' has already been declared.",
                module.getRange().begin
            );

            diagnostics.addLabel(
                diagnostics.getDiagnostics().size() - 1,
                {
                    iterator->second,
                    iterator->second
                },
                "Previous module declaration is here."
            );
        }
    }

    // ============================================================
    // DECLARATION COLLECTION
    // ============================================================

    void SemanticAnalyzer::collectModuleDeclarations(
        ast::ModuleDeclaration &module
    ) {
        currentModuleName = module.name;

        symbols.clear();

        if (module.body) {
            collectDeclarations(*module.body);
        }

        // Preserve this module's independent symbol namespace.
        moduleSymbols[&module] = symbols;
    }

    void SemanticAnalyzer::collectDeclarations(
        ast::Statement &statement
    ) {
        if (auto *block =
                dynamic_cast<ast::BlockStatement *>(&statement)) {
            for (auto &child: block->statements) {
                if (child) {
                    collectDeclarations(*child);
                }
            }

            return;
        }

        if (auto *parallel =
                dynamic_cast<ast::ParallelStatement *>(&statement)) {
            for (auto &branch: parallel->branches) {
                if (branch) {
                    collectDeclarations(*branch);
                }
            }

            return;
        }

        if (auto *declaration =
                dynamic_cast<ast::VariableDeclaration *>(&statement)) {
            declareVariable(*declaration);
            return;
        }

        if (auto *conditional =
                dynamic_cast<ast::IfStatement *>(&statement)) {
            if (conditional->thenBlock) {
                collectDeclarations(*conditional->thenBlock);
            }

            if (conditional->elseBlock) {
                collectDeclarations(*conditional->elseBlock);
            }

            return;
        }

        if (auto *loop =
                dynamic_cast<ast::LoopStatement *>(&statement)) {
            if (loop->body) {
                collectDeclarations(*loop->body);
            }
        }
    }

    // ============================================================
    // VARIABLE DECLARATION
    // ============================================================

    void SemanticAnalyzer::declareVariable(
        ast::VariableDeclaration &declaration
    ) {
        const std::string &name = declaration.name;

        const auto [iterator, inserted] = symbols.emplace(
            name,
            LocalSymbol{
                InvalidSymbolId,
                declaration.getRange().begin
            }
        );

        if (!inserted) {
            auto &diagnostics = context.getDiagnostics();

            diagnostics.error(
                "E0201",
                "Variable '" + name + "' has already been declared.",
                declaration.getRange().begin
            );

            diagnostics.addLabel(
                diagnostics.getDiagnostics().size() - 1,
                {
                    iterator->second.declarationLocation,
                    iterator->second.declarationLocation
                },
                "Previous declaration is here."
            );

            return;
        }

        const SymbolId id = symbolTable.declare(
            declaration.name,
            currentModuleName,
            declaration.type,
            declaration.getRange()
        );

        iterator->second.id = id;
        declaration.symbolId = id;
    }

    // ============================================================
    // PARALLEL COMPOSITION RELATIONSHIPS
    // ============================================================

    void SemanticAnalyzer::buildParallelPeerMap(
        const ast::Program &program
    ) {
        parallelPeers.clear();

        for (const auto &composition: program.parallelCompositions) {
            if (!composition) {
                continue;
            }

            const auto &participants = composition->modules;

            for (const auto *module: participants) {
                if (!module) {
                    continue;
                }

                auto &peers = parallelPeers[module];

                for (const auto *candidate: participants) {
                    if (!candidate || candidate == module) {
                        continue;
                    }

                    peers.push_back(candidate);
                }
            }
        }
    }

    // ============================================================
    // MODULE ANALYSIS
    // ============================================================

    void SemanticAnalyzer::analyzeModule(
        ast::ModuleDeclaration &module
    ) {
        currentModule = &module;
        currentModuleName = module.name;

        const auto iterator = moduleSymbols.find(&module);

        if (iterator == moduleSymbols.end()) {
            return;
        }

        // Restore this module's own declarations.
        symbols = iterator->second;

        if (module.body) {
            analyzeStatement(*module.body);
        }
    }

    // ============================================================
    // STATEMENT ANALYSIS
    // ============================================================

    void SemanticAnalyzer::analyzeStatement(
        ast::Statement &statement
    ) {
        if (auto *block =
                dynamic_cast<ast::BlockStatement *>(&statement)) {
            for (auto &child: block->statements) {
                if (child) {
                    analyzeStatement(*child);
                }
            }

            return;
        }

        if (auto *parallel =
                dynamic_cast<ast::ParallelStatement *>(&statement)) {
            for (auto &branch: parallel->branches) {
                if (branch) {
                    analyzeStatement(*branch);
                }
            }

            return;
        }

        if (dynamic_cast<ast::VariableDeclaration *>(&statement)) {
            return;
        }

        if (auto *assignment =
                dynamic_cast<ast::AssignmentStatement *>(&statement)) {
            assignment->targetSymbolId = resolveVariable(
                assignment->target,
                assignment->getRange().begin
            );

            if (assignment->value) {
                analyzeExpression(*assignment->value);
            }

            return;
        }

        if (auto *assignment =
                dynamic_cast<ast::NextAssignmentStatement *>(&statement)) {
            assignment->targetSymbolId = resolveVariable(
                assignment->target,
                assignment->getRange().begin
            );

            if (assignment->value) {
                analyzeExpression(*assignment->value);
            }

            return;
        }

        if (auto *conditional =
                dynamic_cast<ast::IfStatement *>(&statement)) {
            if (conditional->condition) {
                analyzeExpression(*conditional->condition);
            }

            if (conditional->thenBlock) {
                analyzeStatement(*conditional->thenBlock);
            }

            if (conditional->elseBlock) {
                analyzeStatement(*conditional->elseBlock);
            }

            return;
        }

        if (auto *loop =
                dynamic_cast<ast::LoopStatement *>(&statement)) {
            if (loop->body) {
                analyzeStatement(*loop->body);
            }
        }
    }

    // ============================================================
    // EXPRESSION ANALYSIS
    // ============================================================

    void SemanticAnalyzer::analyzeExpression(
        ast::Expression &expression
    ) {
        if (dynamic_cast<ast::IntegerExpression *>(&expression)) {
            return;
        }

        if (auto *identifier =
                dynamic_cast<ast::IdentifierExpression *>(&expression)) {
            identifier->symbolId = resolveVariable(
                identifier->name,
                identifier->getRange().begin
            );

            return;
        }

        if (auto *unary =
                dynamic_cast<ast::UnaryExpression *>(&expression)) {
            if (unary->operand) {
                analyzeExpression(*unary->operand);
            }

            return;
        }

        if (auto *binary =
                dynamic_cast<ast::BinaryExpression *>(&expression)) {
            if (binary->left) {
                analyzeExpression(*binary->left);
            }

            if (binary->right) {
                analyzeExpression(*binary->right);
            }
        }
    }

    // ============================================================
    // SYMBOL RESOLUTION
    // ============================================================

    SymbolId SemanticAnalyzer::resolveVariable(
        const std::string &name,
        core::SourceLocation location
    ) {
        // --------------------------------------------------------
        // 1. Local declaration always takes precedence.
        // --------------------------------------------------------

        const auto local = symbols.find(name);

        if (local != symbols.end()) {
            return local->second.id;
        }

        // --------------------------------------------------------
        // 2. Search declarations in parallel composition peers.
        // --------------------------------------------------------

        std::vector<const LocalSymbol *> candidates;

        const auto peers = parallelPeers.find(currentModule);

        if (peers != parallelPeers.end()) {
            for (const auto *peer: peers->second) {
                const auto peerSymbols = moduleSymbols.find(peer);

                if (peerSymbols == moduleSymbols.end()) {
                    continue;
                }

                const auto candidate =
                        peerSymbols->second.find(name);

                if (candidate == peerSymbols->second.end()) {
                    continue;
                }

                if (candidate->second.id == InvalidSymbolId) {
                    continue;
                }

                candidates.push_back(&candidate->second);
            }
        }

        // --------------------------------------------------------
        // 3. Exactly one peer declaration: resolve successfully.
        // --------------------------------------------------------

        if (candidates.size() == 1) {
            return candidates.front()->id;
        }

        // --------------------------------------------------------
        // 4. Multiple peer declarations: ambiguous reference.
        // --------------------------------------------------------

        if (candidates.size() > 1) {
            auto &diagnostics = context.getDiagnostics();

            diagnostics.error(
                "E0204",
                "Reference to variable '" + name +
                "' is ambiguous across parallel modules.",
                location
            );

            const std::size_t diagnosticIndex =
                    diagnostics.getDiagnostics().size() - 1;

            for (const auto *candidate: candidates) {
                diagnostics.addLabel(
                    diagnosticIndex,
                    {
                        candidate->declarationLocation,
                        candidate->declarationLocation
                    },
                    "Matching declaration is here."
                );
            }

            return InvalidSymbolId;
        }

        // --------------------------------------------------------
        // 5. No declaration found.
        // --------------------------------------------------------

        context.getDiagnostics().error(
            "E0202",
            "Use of undeclared variable '" + name + "'.",
            location
        );

        return InvalidSymbolId;
    }
} // namespace kiesel::quartz
