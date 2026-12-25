#pragma once

#include "kiesel/core/CompilationContext.hpp"
#include "kiesel/quartz/Token.hpp"
#include "kiesel/quartz/ast/AST.hpp"

#include <memory>
#include <string>
#include <vector>

namespace kiesel::quartz {
    class Parser {
    public:
        Parser(core::CompilationContext &context, const std::vector<Token> &tokens);

        std::unique_ptr<ast::Program> parseProgram();

    private:
        core::CompilationContext &context;
        const std::vector<Token> &tokens;

        std::size_t position = 0;

        const Token &current() const noexcept;

        const Token &previous() const noexcept;

        const Token &peek(std::size_t distance = 1) const noexcept;

        bool isAtEnd() const noexcept;

        const Token &advance() noexcept;

        bool check(TokenKind kind) const noexcept;

        bool match(TokenKind kind) noexcept;

        bool expect(TokenKind kind, const std::string &message);

        void reportError(std::string message, core::SourceLocation location);

        void synchronize();

        void synchronizeModule();

        std::unique_ptr<ast::ModuleDeclaration> parseModule();

        std::unique_ptr<ast::BlockStatement> parseBlock();

        ast::StatementPtr parseStatement();

        ast::StatementPtr parseStatementAtom();

        ast::StatementPtr parseVariableDeclaration();

        ast::StatementPtr parseAssignment();

        ast::StatementPtr parseNextAssignment();

        ast::StatementPtr parseIfStatement();

        ast::StatementPtr parseLoopStatement();

        ast::StatementPtr parsePauseStatement();

        ast::ExpressionPtr parseExpression();

        ast::ExpressionPtr parseBinaryExpression(int minimumPrecedence);

        ast::ExpressionPtr parseUnaryExpression();

        ast::ExpressionPtr parsePrimaryExpression();

        ast::StatementPtr parseEmitStatement();

        int getPrecedence(TokenKind kind) const noexcept;

        core::SourceRange makeRange(core::SourceLocation begin, core::SourceLocation end) const noexcept;
    };
} // namespace kiesel::quartz
