#pragma once

#include "kiesel/core/SourceLocation.hpp"
#include "kiesel/quartz/Symbol.hpp"

#include "kiesel/quartz/Type.hpp"
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kiesel::quartz::ast {
    // ============================================================
    // BASE NODES
    // ============================================================

    class ASTNode {
    public:
        explicit ASTNode(core::SourceRange sourceRange)
            : range(sourceRange) {
        }

        virtual ~ASTNode() = default;

        const core::SourceRange &getRange() const noexcept { return range; }

        void setRange(core::SourceRange sourceRange) noexcept { range = sourceRange; }

    private:
        core::SourceRange range;
    };

    // ============================================================
    // EXPRESSION NODES
    // ============================================================

    class Expression : public ASTNode {
    public:
        using ASTNode::ASTNode;

        virtual ~Expression() = default;
    };

    using ExpressionPtr = std::unique_ptr<Expression>;

    // Integer literal: 10, 25, 100

    class IntegerExpression final : public Expression {
    public:
        IntegerExpression(long long value, core::SourceRange range)
            : Expression(range)
              , value(value) {
        }

        long long value;
    };

    // Identifier: count, result

    class IdentifierExpression final : public Expression {
    public:
        IdentifierExpression(std::string name, core::SourceRange range)
            : Expression(range)
              , name(std::move(name)) {
        }

        std::string name;
        SymbolId symbolId = InvalidSymbolId;
    };

    // Unary expression: -value, !condition

    class UnaryExpression final : public Expression {
    public:
        UnaryExpression(std::string operation, ExpressionPtr operand, core::SourceRange range)
            : Expression(range)
              , operation(std::move(operation))
              , operand(std::move(operand)) {
        }

        std::string operation;

        ExpressionPtr operand;
    };

    // Binary expression: count + 1, count < 5

    class BinaryExpression final : public Expression {
    public:
        BinaryExpression(std::string operation,
                         ExpressionPtr left,
                         ExpressionPtr right,
                         core::SourceRange range)
            : Expression(range)
              , operation(std::move(operation))
              , left(std::move(left))
              , right(std::move(right)) {
        }

        std::string operation;

        ExpressionPtr left;
        ExpressionPtr right;
    };

    // ============================================================
    // STATEMENT NODES
    // ============================================================

    class Statement : public ASTNode {
    public:
        using ASTNode::ASTNode;

        virtual ~Statement() = default;
    };

    using StatementPtr = std::unique_ptr<Statement>;

    // Block: { statement; statement; }

    class BlockStatement final : public Statement {
    public:
        explicit BlockStatement(core::SourceRange range)
            : Statement(range) {
        }

        std::vector<StatementPtr> statements;
    };

    // Parallel composition: branch1 || branch2 || branch3

    class ParallelStatement final : public Statement {
    public:
        explicit ParallelStatement(core::SourceRange range)
            : Statement(range) {
        }

        std::vector<StatementPtr> branches;
    };

    // Variable declaration: int count;

    class VariableDeclaration final : public Statement {
    public:
        VariableDeclaration(Type type, std::string name, core::SourceRange range)
            : Statement(range)
              , type(type)
              , name(std::move(name)) {
        }

        Type type;
        std::string name;
        SymbolId symbolId = InvalidSymbolId;
    };

    // Normal assignment: count = 10;

    class AssignmentStatement final : public Statement {
    public:
        AssignmentStatement(std::string target, ExpressionPtr value, core::SourceRange range)
            : Statement(range)
              , target(std::move(target))
              , value(std::move(value)) {
        }

        std::string target;
        SymbolId targetSymbolId = InvalidSymbolId;
        ExpressionPtr value;
    };

    // Next assignment: next(count) = count + 1;

    class NextAssignmentStatement final : public Statement {
    public:
        NextAssignmentStatement(std::string target, ExpressionPtr value, core::SourceRange range)
            : Statement(range)
              , target(std::move(target))
              , value(std::move(value)) {
        }

        std::string target;
        SymbolId targetSymbolId = InvalidSymbolId;
        ExpressionPtr value;
    };

    // Conditional: if (...) { } else { }

    class IfStatement final : public Statement {
    public:
        IfStatement(ExpressionPtr condition,
                    std::unique_ptr<BlockStatement> thenBlock,
                    std::unique_ptr<BlockStatement> elseBlock,
                    core::SourceRange range)
            : Statement(range)
              , condition(std::move(condition))
              , thenBlock(std::move(thenBlock))
              , elseBlock(std::move(elseBlock)) {
        }

        ExpressionPtr condition;

        std::unique_ptr<BlockStatement> thenBlock;

        std::unique_ptr<BlockStatement> elseBlock;
    };

    // Loop: loop { }

    class LoopStatement final : public Statement {
    public:
        LoopStatement(std::unique_ptr<BlockStatement> body, core::SourceRange range)
            : Statement(range)
              , body(std::move(body)) {
        }

        std::unique_ptr<BlockStatement> body;
    };

    // Pause: pause;

    class PauseStatement final : public Statement {
    public:
        using Statement::Statement;
    };

    // Emit event: emit(event);

    class EmitStatement final : public Statement {
    public:
        EmitStatement(std::string eventName, core::SourceRange range)
            : Statement(range)
              , eventName(std::move(eventName)) {
        }

        std::string eventName;
    };

    // ============================================================
    // MODULE NODE
    // ============================================================

    class ModuleDeclaration final : public ASTNode {
    public:
        ModuleDeclaration(std::string name,
                          std::unique_ptr<BlockStatement> body,
                          core::SourceRange range)
            : ASTNode(range)
              , name(std::move(name))
              , body(std::move(body)) {
        }

        std::string name;

        std::unique_ptr<BlockStatement> body;
    };

    // Parallel composition of modules: module A() {} || module B() {}

    class ParallelComposition final : public ASTNode {
    public:
        explicit ParallelComposition(core::SourceRange range)
            : ASTNode(range) {
        }

        // Non-owning references. Program owns the module declarations.
        std::vector<ModuleDeclaration *> modules;
    };

    // ============================================================
    // COMPLETE PROGRAM
    // ============================================================

    class Program final : public ASTNode {
    public:
        explicit Program(core::SourceRange range)
            : ASTNode(range) {
        }

        std::vector<std::unique_ptr<ModuleDeclaration> > modules;

        std::vector<std::unique_ptr<ParallelComposition> > parallelCompositions;
    };
} // namespace kiesel::quartz::ast
