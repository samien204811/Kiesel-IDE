#pragma once

#include "kiesel/core/CompilationContext.hpp"
#include "kiesel/quartz/SymbolTable.hpp"
#include "kiesel/quartz/ast/AST.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace kiesel::quartz {
    class SemanticAnalyzer {
    public:
        explicit SemanticAnalyzer(core::CompilationContext &context);

        bool analyze(ast::Program &program);

        [[nodiscard]]
        const SymbolTable &getSymbolTable() const noexcept {
            return symbolTable;
        }

    private:
        struct LocalSymbol {
            SymbolId id = InvalidSymbolId;
            core::SourceLocation declarationLocation;
        };

        using LocalSymbolMap =
        std::unordered_map<std::string, LocalSymbol>;

        using ModuleTable =
        std::unordered_map<std::string, core::SourceLocation>;

        using ModuleSymbolMap =
        std::unordered_map<
            const ast::ModuleDeclaration *,
            LocalSymbolMap
        >;

        using ParallelPeerMap =
        std::unordered_map<
            const ast::ModuleDeclaration *,
            std::vector<const ast::ModuleDeclaration *>
        >;

        core::CompilationContext &context;

        SymbolTable symbolTable;

        ModuleTable modules;
        ModuleSymbolMap moduleSymbols;
        ParallelPeerMap parallelPeers;

        LocalSymbolMap symbols;

        std::string currentModuleName;

        const ast::ModuleDeclaration *currentModule = nullptr;

        void collectModuleDeclarations(
            ast::ModuleDeclaration &module
        );

        void collectDeclarations(ast::Statement &statement);

        void buildParallelPeerMap(const ast::Program &program);

        void analyzeModule(ast::ModuleDeclaration &module);

        void analyzeStatement(ast::Statement &statement);

        void analyzeExpression(ast::Expression &expression);

        void declareVariable(ast::VariableDeclaration &declaration);

        [[nodiscard]]
        SymbolId resolveVariable(
            const std::string &name,
            core::SourceLocation location
        );

        void validateModuleName(
            const ast::ModuleDeclaration &module
        );
    };
} // namespace kiesel::quartz
