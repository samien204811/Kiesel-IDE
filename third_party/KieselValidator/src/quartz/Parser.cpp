#include "kiesel/quartz/Parser.hpp"

#include <stdexcept>
#include <string>
#include <utility>

namespace kiesel::quartz {
    Parser::Parser(core::CompilationContext &context, const std::vector<Token> &tokens)
        : context(context)
          , tokens(tokens) {
    }

    const Token &Parser::current() const noexcept {
        return tokens[position];
    }

    const Token &Parser::previous() const noexcept {
        return tokens[position - 1];
    }

    const Token &Parser::peek(std::size_t distance) const noexcept {
        const std::size_t index = position + distance;

        if (index >= tokens.size()) {
            return tokens.back();
        }

        return tokens[index];
    }

    bool Parser::isAtEnd() const noexcept {
        return current().kind == TokenKind::EndOfFile;
    }

    const Token &Parser::advance() noexcept {
        if (!isAtEnd()) {
            ++position;
        }

        return previous();
    }

    bool Parser::check(TokenKind kind) const noexcept {
        return current().kind == kind;
    }

    bool Parser::match(TokenKind kind) noexcept {
        if (!check(kind)) {
            return false;
        }

        advance();
        return true;
    }

    bool Parser::expect(TokenKind kind, const std::string &message) {
        if (match(kind)) {
            return true;
        }

        reportError(message, current().range.begin);
        return false;
    }

    void Parser::reportError(std::string message, core::SourceLocation location) {
        context.getDiagnostics().error("E0100", std::move(message), location);
    }

    core::SourceRange Parser::makeRange(core::SourceLocation begin,
                                        core::SourceLocation end) const noexcept {
        return {begin, end};
    }

    // ============================================================
    // PROGRAM
    // ============================================================

    std::unique_ptr<ast::Program> Parser::parseProgram() {
        const auto begin = current().range.begin;

        auto program =
                std::make_unique<ast::Program>(makeRange(begin, begin));

        while (!isAtEnd()) {
            if (!check(TokenKind::KwModule)) {
                reportError(
                    "Expected a module declaration.",
                    current().range.begin
                );

                synchronizeModule();
                continue;
            }

            auto firstModule = parseModule();

            if (!firstModule) {
                synchronizeModule();
                continue;
            }

            ast::ModuleDeclaration *firstModulePtr =
                    firstModule.get();

            const auto compositionBegin =
                    firstModule->getRange().begin;

            const auto firstModuleEnd =
                    firstModule->getRange().end;

            program->modules.push_back(std::move(firstModule));

            if (!match(TokenKind::Parallel)) {
                continue;
            }

            auto composition =
                    std::make_unique<ast::ParallelComposition>(
                        makeRange(compositionBegin, firstModuleEnd)
                    );

            composition->modules.push_back(firstModulePtr);

            core::SourceLocation compositionEnd =
                    firstModuleEnd;

            while (true) {
                if (!check(TokenKind::KwModule)) {
                    reportError(
                        "Expected a module declaration after '||'.",
                        current().range.begin
                    );

                    break;
                }

                auto nextModule = parseModule();

                if (!nextModule) {
                    synchronizeModule();
                    break;
                }

                ast::ModuleDeclaration *nextModulePtr =
                        nextModule.get();

                compositionEnd = nextModule->getRange().end;

                program->modules.push_back(std::move(nextModule));

                composition->modules.push_back(nextModulePtr);

                if (!match(TokenKind::Parallel)) {
                    break;
                }
            }

            composition->setRange(
                makeRange(compositionBegin, compositionEnd)
            );

            if (composition->modules.size() >= 2) {
                program->parallelCompositions.push_back(
                    std::move(composition)
                );
            }
        }

        program->setRange(
            makeRange(begin, current().range.end)
        );

        return program;
    }

    // ============================================================
    // MODULE
    // ============================================================

    std::unique_ptr<ast::ModuleDeclaration> Parser::parseModule() {
        const auto begin = current().range.begin;

        advance(); // module

        if (!check(TokenKind::Identifier)) {
            reportError("Expected a module name after 'module'.", current().range.begin);

            return nullptr;
        }

        const std::string name = advance().lexeme;

        if (!expect(TokenKind::LeftParen, "Expected '(' after module name.")) {
            return nullptr;
        }

        if (!expect(TokenKind::RightParen, "Expected ')' after module parameter list.")) {
            return nullptr;
        }

        auto body = parseBlock();

        if (!body) {
            return nullptr;
        }

        const auto end = body->getRange().end;

        return std::make_unique<ast::ModuleDeclaration>(name, std::move(body), makeRange(begin, end));
    }

    // ============================================================
    // BLOCK
    // ============================================================

    std::unique_ptr<ast::BlockStatement> Parser::parseBlock() {
        if (!check(TokenKind::LeftBrace)) {
            reportError("Expected '{' to begin a block.", current().range.begin);

            return nullptr;
        }

        const auto begin = advance().range.begin;

        auto block = std::make_unique<ast::BlockStatement>(makeRange(begin, begin));

        while (!check(TokenKind::RightBrace) && !isAtEnd()) {
            const std::size_t previousPosition = position;

            auto statement = parseStatement();

            if (statement) {
                block->statements.push_back(std::move(statement));
            } else {
                synchronize();
            }

            // Defensive progress check.
            if (position == previousPosition) {
                advance();
            }
        }

        if (!expect(TokenKind::RightBrace, "Expected '}' to close the block.")) {
            return nullptr;
        }

        block->setRange(makeRange(begin, previous().range.end));

        return block;

        return block;
    }

    // ============================================================
    // STATEMENTS
    // ============================================================

    ast::StatementPtr Parser::parseStatement() {
        auto first = parseStatementAtom();

        if (!first) {
            return nullptr;
        }

        if (!check(TokenKind::Parallel)) {
            return first;
        }

        auto isProcessBranch = [](const ast::Statement *statement) {
            return dynamic_cast<const ast::BlockStatement *>(statement)
                   != nullptr
                   || dynamic_cast<const ast::LoopStatement *>(statement)
                   != nullptr;
        };

        const auto begin = first->getRange().begin;

        bool valid = isProcessBranch(first.get());

        if (!valid) {
            reportError(
                "A parallel branch must be a block or loop.",
                first->getRange().begin
            );
        }

        auto parallel =
                std::make_unique<ast::ParallelStatement>(
                    makeRange(begin, first->getRange().end)
                );

        parallel->branches.push_back(std::move(first));

        while (match(TokenKind::Parallel)) {
            auto branch = parseStatementAtom();

            if (!branch) {
                return nullptr;
            }

            if (!isProcessBranch(branch.get())) {
                reportError(
                    "A parallel branch must be a block or loop.",
                    branch->getRange().begin
                );

                valid = false;
            }

            const auto end = branch->getRange().end;

            parallel->branches.push_back(std::move(branch));

            parallel->setRange(makeRange(begin, end));
        }

        if (!valid) {
            return nullptr;
        }

        return parallel;
    }

    ast::StatementPtr Parser::parseStatementAtom() {
        if (check(TokenKind::LeftBrace)) {
            return parseBlock();
        }

        if (check(TokenKind::KwInt)) {
            return parseVariableDeclaration();
        }

        if (check(TokenKind::KwNext)) {
            return parseNextAssignment();
        }

        if (check(TokenKind::KwIf)) {
            return parseIfStatement();
        }

        if (check(TokenKind::KwLoop)) {
            return parseLoopStatement();
        }

        if (check(TokenKind::KwPause)) {
            return parsePauseStatement();
        }

        if (check(TokenKind::KwEmit)) {
            return parseEmitStatement();
        }

        if (check(TokenKind::Identifier)) {
            return parseAssignment();
        }

        reportError("Expected a statement.", current().range.begin);

        return nullptr;
    }

    // emit(event);

    ast::StatementPtr Parser::parseEmitStatement() {
        const auto begin = advance().range.begin;

        if (!expect(TokenKind::LeftParen, "Expected '(' after 'emit'.")) {
            return nullptr;
        }

        if (!check(TokenKind::Identifier)) {
            reportError("Expected an event name inside emit(...).", current().range.begin);
            return nullptr;
        }

        const std::string eventName = advance().lexeme;

        if (!expect(TokenKind::RightParen, "Expected ')' after event name.")) {
            return nullptr;
        }

        if (!expect(TokenKind::Semicolon, "Expected ';' after emit statement.")) {
            return nullptr;
        }

        return std::make_unique<ast::EmitStatement>(eventName, makeRange(begin, previous().range.end));
    }

    // int count;

    ast::StatementPtr Parser::parseVariableDeclaration() {
        const auto begin = advance().range.begin;

        if (!check(TokenKind::Identifier)) {
            reportError("Expected a variable name after 'int'.", current().range.begin);

            return nullptr;
        }

        const std::string name = advance().lexeme;

        if (!expect(TokenKind::Semicolon, "Expected ';' after variable declaration.")) {
            return nullptr;
        }

        return std::make_unique<ast::VariableDeclaration>(Type::getInt(),
                                                          name,
                                                          makeRange(begin, previous().range.end));
    }

    // count = expression;

    ast::StatementPtr Parser::parseAssignment() {
        const auto begin = current().range.begin;

        const std::string target = advance().lexeme;

        if (!expect(TokenKind::Assign, "Expected '=' after assignment target.")) {
            return nullptr;
        }

        auto value = parseExpression();

        if (!value) {
            return nullptr;
        }

        if (!expect(TokenKind::Semicolon, "Expected ';' after assignment.")) {
            return nullptr;
        }

        return std::make_unique<ast::AssignmentStatement>(target,
                                                          std::move(value),
                                                          makeRange(begin, previous().range.end));
    }

    // next(count) = expression;

    ast::StatementPtr Parser::parseNextAssignment() {
        const auto begin = advance().range.begin;

        if (!expect(TokenKind::LeftParen, "Expected '(' after 'next'.")) {
            return nullptr;
        }

        if (!check(TokenKind::Identifier)) {
            reportError("Expected a variable name inside next(...).", current().range.begin);

            return nullptr;
        }

        const std::string target = advance().lexeme;

        if (!expect(TokenKind::RightParen, "Expected ')' after next assignment target.")) {
            return nullptr;
        }

        if (!expect(TokenKind::Assign, "Expected '=' after next(...).")) {
            return nullptr;
        }

        auto value = parseExpression();

        if (!value) {
            return nullptr;
        }

        if (!expect(TokenKind::Semicolon, "Expected ';' after next assignment.")) {
            return nullptr;
        }

        return std::make_unique<ast::NextAssignmentStatement>(target,
                                                              std::move(value),
                                                              makeRange(begin, previous().range.end));
    }

    // if (condition) { ... } else { ... }

    ast::StatementPtr Parser::parseIfStatement() {
        const auto begin = advance().range.begin;

        if (!expect(TokenKind::LeftParen, "Expected '(' after 'if'.")) {
            return nullptr;
        }

        auto condition = parseExpression();

        if (!condition) {
            return nullptr;
        }

        if (!expect(TokenKind::RightParen, "Expected ')' after if condition.")) {
            return nullptr;
        }

        auto thenBlock = parseBlock();

        if (!thenBlock) {
            return nullptr;
        }

        std::unique_ptr<ast::BlockStatement> elseBlock;

        if (match(TokenKind::KwElse)) {
            elseBlock = parseBlock();

            if (!elseBlock) {
                return nullptr;
            }
        }

        const auto end = elseBlock ? elseBlock->getRange().end : thenBlock->getRange().end;

        return std::make_unique<ast::IfStatement>(std::move(condition),
                                                  std::move(thenBlock),
                                                  std::move(elseBlock),
                                                  makeRange(begin, end));
    }

    // loop { ... }

    ast::StatementPtr Parser::parseLoopStatement() {
        const auto begin = advance().range.begin;

        auto body = parseBlock();

        if (!body) {
            return nullptr;
        }

        return std::make_unique<ast::LoopStatement>(std::move(body),
                                                    makeRange(begin, previous().range.end));
    }

    // pause;

    ast::StatementPtr Parser::parsePauseStatement() {
        const auto begin = advance().range.begin;

        if (!expect(TokenKind::Semicolon, "Expected ';' after 'pause'.")) {
            return nullptr;
        }

        return std::make_unique<ast::PauseStatement>(makeRange(begin, previous().range.end));
    }

    // ============================================================
    // EXPRESSIONS
    // ============================================================

    ast::ExpressionPtr Parser::parseExpression() {
        return parseBinaryExpression(1);
    }

    int Parser::getPrecedence(TokenKind kind) const noexcept {
        switch (kind) {
            case TokenKind::LogicalOr:
            case TokenKind::KwOr:
                return 1;

            case TokenKind::LogicalAnd:
                return 2;

            case TokenKind::Equal:
            case TokenKind::NotEqual:
                return 3;

            case TokenKind::Less:
            case TokenKind::LessEqual:
            case TokenKind::Greater:
            case TokenKind::GreaterEqual:
                return 4;

            case TokenKind::Plus:
            case TokenKind::Minus:
                return 5;

            case TokenKind::Star:
            case TokenKind::Slash:
            case TokenKind::Percent:
                return 6;

            default:
                return 0;
        }
    }

    ast::ExpressionPtr Parser::parseBinaryExpression(int minimumPrecedence) {
        auto left = parseUnaryExpression();

        if (!left) {
            return nullptr;
        }

        while (true) {
            const int precedence = getPrecedence(current().kind);

            if (precedence < minimumPrecedence) {
                break;
            }

            const std::string operation = advance().lexeme;

            auto right = parseBinaryExpression(precedence + 1);

            if (!right) {
                return nullptr;
            }

            const auto range = makeRange(left->getRange().begin, right->getRange().end);

            left = std::make_unique<ast::BinaryExpression>(operation,
                                                           std::move(left),
                                                           std::move(right),
                                                           range);
        }

        return left;
    }

    ast::ExpressionPtr Parser::parseUnaryExpression() {
        if (check(TokenKind::Minus) || check(TokenKind::Plus) || check(TokenKind::LogicalNot)) {
            const auto begin = current().range.begin;
            const std::string operation = advance().lexeme;

            auto operand = parseUnaryExpression();

            if (!operand) {
                return nullptr;
            }

            const auto end = operand->getRange().end;

            return std::make_unique<ast::UnaryExpression>(operation,
                                                          std::move(operand),
                                                          makeRange(begin, end));
        }

        return parsePrimaryExpression();
    }

    ast::ExpressionPtr Parser::parsePrimaryExpression() {
        if (check(TokenKind::IntegerLiteral)) {
            const Token token = advance();

            try {
                const long long value = std::stoll(token.lexeme);

                return std::make_unique<ast::IntegerExpression>(value, token.range);
            } catch (const std::exception &) {
                reportError("Integer literal is outside the supported range.", token.range.begin);

                return nullptr;
            }
        }

        if (check(TokenKind::Identifier)) {
            const Token token = advance();

            return std::make_unique<ast::IdentifierExpression>(token.lexeme, token.range);
        }

        if (match(TokenKind::LeftParen)) {
            auto expression = parseExpression();

            if (!expression) {
                return nullptr;
            }

            if (!expect(TokenKind::RightParen, "Expected ')' after expression.")) {
                return nullptr;
            }

            return expression;
        }

        reportError("Expected an expression.", current().range.begin);

        return nullptr;
    }

    // ============================================================
    // ERROR RECOVERY
    // ============================================================

    void Parser::synchronize() {
        while (!isAtEnd()) {
            if (previous().kind == TokenKind::Semicolon) {
                return;
            }

            switch (current().kind) {
                case TokenKind::KwInt:
                case TokenKind::KwNext:
                case TokenKind::KwIf:
                case TokenKind::KwLoop:
                case TokenKind::KwPause:
                case TokenKind::KwElse:
                case TokenKind::RightBrace:
                    return;

                default:
                    break;
            }

            advance();
        }
    }

    void Parser::synchronizeModule() {
        while (!isAtEnd()) {
            if (check(TokenKind::KwModule)) {
                return;
            }

            advance();
        }
    }
} // namespace kiesel::quartz
