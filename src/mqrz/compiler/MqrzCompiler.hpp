#pragma once

#include "MqrzToken.hpp"
#include "MqrzLexer.hpp"
#include "../MqrzBytecode.hpp"

#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace mqrz::compiler {
    struct CompileResult {
        bool success = false;
        mqrz::Program program;
        std::vector<Diagnostic> diagnostics;
    };

    class Compiler {
    public:
        CompileResult compile(const std::string &source) {
            CompileResult result;

            Lexer lexer(source);
            std::vector<Token> tokens;

            if (!lexer.tokenize(tokens, result.diagnostics)) {
                return result;
            }

            tokens_ = std::move(tokens);
            position_ = 0;
            program_ = {};
            symbols_.clear();
            failed_ = false;
            diagnostics_.clear();
            displayDeclared_ = false;

            while (!check(TokenType::End) && !failed_) {
                parseStatement();
            }

            if (!failed_) {
                // Every program must have a valid termination instruction.
                emit(mqrz::Op::Halt, 0, 0, current().line);
            }

            if (!failed_) {
                result.program = std::move(program_);
                result.success = true;
            } else {
                result.diagnostics = diagnostics_;
            }

            return result;
        }

    private:
        enum class SymbolKind {
            Pin,
            Constant,
            Display
        };

        enum class ConditionValueType {
            Boolean,
            Integer
        };

        struct Symbol {
            SymbolKind kind;
            uint16_t index;
        };

        std::vector<Token> tokens_;
        std::size_t position_ = 0;

        mqrz::Program program_;
        std::unordered_map<std::string, Symbol> symbols_;

        std::vector<Diagnostic> diagnostics_;
        bool failed_ = false;
        bool displayDeclared_ = false;

        const Token &current() const {
            return tokens_[position_];
        }

        const Token &previous() const {
            return tokens_[position_ - 1];
        }

        bool check(TokenType type) const {
            return current().type == type;
        }

        bool checkIdentifier(const std::string &name) const {
            return check(TokenType::Identifier) &&
                   current().text == name;
        }

        const Token &advance() {
            if (!check(TokenType::End)) {
                ++position_;
            }

            return previous();
        }

        bool match(TokenType type) {
            if (!check(type)) {
                return false;
            }

            advance();
            return true;
        }

        bool matchIdentifier(const std::string &name) {
            if (!checkIdentifier(name)) {
                return false;
            }

            advance();
            return true;
        }

        bool expect(TokenType type, const std::string &message) {
            if (match(type)) {
                return true;
            }

            error(current(), message);
            return false;
        }

        bool expectIdentifier(
            const std::string &message,
            std::string &output
        ) {
            if (!check(TokenType::Identifier)) {
                error(current(), message);
                return false;
            }

            output = advance().text;
            return true;
        }

        void error(const Token &token, const std::string &message) {
            if (failed_) {
                return;
            }

            failed_ = true;

            diagnostics_.push_back({
                token.line,
                token.column,
                message
            });
        }

        void parseStatement() {
            if (matchIdentifier("pin")) {
                parsePinDeclaration();
                return;
            }

            if (matchIdentifier("const")) {
                parseConstantDeclaration();
                return;
            }

            if (matchIdentifier("display")) {
                parseDisplayDeclaration();
                return;
            }

            if (matchIdentifier("write")) {
                parseWrite();
                return;
            }

            if (matchIdentifier("pause")) {
                parsePause();
                return;
            }

            if (matchIdentifier("loop")) {
                parseLoop();
                return;
            }

            if (matchIdentifier("if")) {
                parseIf();
                return;
            }

            if (matchIdentifier("halt")) {
                parseHalt();
                return;
            }

            if (check(TokenType::Identifier) &&
                position_ + 1 < tokens_.size() &&
                tokens_[position_ + 1].type == TokenType::Dot) {
                parseDisplayMethod();
                return;
            }

            error(current(), "Expected a declaration or statement");
        }

        bool declareSymbol(
            const std::string &name,
            SymbolKind kind,
            uint16_t index
        ) {
            if (symbols_.find(name) != symbols_.end()) {
                error(previous(), "Duplicate declaration: " + name);
                return false;
            }

            symbols_.emplace(name, Symbol{kind, index});
            return true;
        }

        void parsePinDeclaration() {
            std::string name;

            if (!expectIdentifier("Expected pin name", name)) {
                return;
            }

            if (!expect(TokenType::Equal, "Expected '=' after pin name")) {
                return;
            }

            uint8_t kind = 0;

            if (matchIdentifier("input")) {
                kind = 0;
            } else if (matchIdentifier("output")) {
                kind = 1;
            } else {
                error(current(), "Expected input(...) or output(...)");
                return;
            }

            if (!expect(TokenType::LeftParen, "Expected '(' after pin type")) {
                return;
            }

            if (!check(TokenType::Number)) {
                error(current(), "Expected GPIO number");
                return;
            }

            uint32_t gpio = 0;

            if (!parseUnsignedNumber(gpio)) {
                return;
            }

            if (gpio > std::numeric_limits<uint8_t>::max()) {
                error(previous(), "GPIO number exceeds the supported range");
                return;
            }

            if (!expect(TokenType::RightParen, "Expected ')' after GPIO number")) {
                return;
            }

            if (!expect(TokenType::Semicolon, "Expected ';' after pin declaration")) {
                return;
            }

            if (program_.pins.size() >
                std::numeric_limits<uint8_t>::max()) {
                error(previous(), "Too many pin declarations (maximum 256)");
                return;
            }

            const uint16_t portId =
                    static_cast<uint16_t>(program_.pins.size());

            if (!declareSymbol(name, SymbolKind::Pin, portId)) {
                return;
            }

            program_.pins.push_back({
                portId,
                kind,
                static_cast<uint8_t>(gpio)
            });
        }

        void parseConstantDeclaration() {
            uint8_t tag = 1;

            if (matchIdentifier("int")) {
                tag = 1;
            } else if (matchIdentifier("bool")) {
                tag = 0;
            } else {
                error(current(), "Expected constant type 'int' or 'bool'");
                return;
            }

            std::string name;

            if (!expectIdentifier("Expected constant name", name)) {
                return;
            }

            if (!expect(TokenType::Equal, "Expected '=' after constant name")) {
                return;
            }

            int32_t value = 0;

            if (tag == 1) {
                uint32_t parsed = 0;

                if (!check(TokenType::Number)) {
                    error(current(), "Expected integer constant value");
                    return;
                }

                if (!parseUnsignedNumber(parsed)) {
                    return;
                }

                if (parsed >
                    static_cast<uint32_t>(
                        std::numeric_limits<int32_t>::max()
                    )) {
                    error(previous(), "Integer constant exceeds int32 range");
                    return;
                }

                value = static_cast<int32_t>(parsed);
            } else {
                if (matchIdentifier("true")) {
                    value = 1;
                } else if (matchIdentifier("false")) {
                    value = 0;
                } else {
                    error(current(), "Expected 'true' or 'false'");
                    return;
                }
            }

            if (!expect(TokenType::Semicolon, "Expected ';' after constant declaration")) {
                return;
            }

            if (program_.consts.size() >
                std::numeric_limits<uint16_t>::max()) {
                error(previous(), "Too many constants");
                return;
            }

            const uint16_t index =
                    static_cast<uint16_t>(program_.consts.size());

            if (!declareSymbol(name, SymbolKind::Constant, index)) {
                return;
            }

            program_.consts.push_back({tag, value});
        }

        void parseDisplayDeclaration() {
            const Token declarationToken = previous();

            if (displayDeclared_) {
                error(declarationToken, "Only one display is currently supported");
                return;
            }

            std::string name;

            if (!expectIdentifier("Expected display name", name)) {
                return;
            }

            if (!expect(TokenType::Equal, "Expected '=' after display name")) {
                return;
            }

            if (!matchIdentifier("ssd1306")) {
                error(current(), "Expected ssd1306(...) display constructor");
                return;
            }

            if (!expect(TokenType::LeftParen, "Expected '(' after ssd1306")) {
                return;
            }

            if (!check(TokenType::Number)) {
                error(current(), "Expected display width");
                return;
            }

            uint32_t width = 0;

            if (!parseUnsignedNumber(width)) {
                return;
            }

            if (!expect(TokenType::Comma, "Expected ',' between display dimensions")) {
                return;
            }

            if (!check(TokenType::Number)) {
                error(current(), "Expected display height");
                return;
            }

            uint32_t height = 0;

            if (!parseUnsignedNumber(height)) {
                return;
            }

            if (!expect(TokenType::RightParen, "Expected ')' after display dimensions")) {
                return;
            }

            if (!expect(TokenType::Semicolon, "Expected ';' after display declaration")) {
                return;
            }

            if (width == 0 || width > 255) {
                error(declarationToken, "Display width must be between 1 and 255");
                return;
            }

            if (height == 0 || height > 255) {
                error(declarationToken, "Display height must be between 1 and 255");
                return;
            }

            if (!declareSymbol(name, SymbolKind::Display, 0)) {
                return;
            }

            displayDeclared_ = true;

            emit(
                mqrz::Op::DisplayInit,
                static_cast<uint8_t>(width),
                static_cast<uint16_t>(height),
                declarationToken.line
            );
        }

        void parseDisplayMethod() {
            const Token objectToken = current();

            std::string displayName;

            if (!expectIdentifier("Expected display name", displayName)) {
                return;
            }

            if (!expect(TokenType::Dot, "Expected '.' after display name")) {
                return;
            }

            std::string methodName;

            if (!expectIdentifier("Expected display method name", methodName)) {
                return;
            }

            const auto displayIt = symbols_.find(displayName);

            if (displayIt == symbols_.end() ||
                displayIt->second.kind != SymbolKind::Display) {
                error(objectToken, "Unknown display: " + displayName);
                return;
            }

            if (!expect(TokenType::LeftParen, "Expected '(' after display method")) {
                return;
            }

            if (methodName == "clear") {
                if (!expect(TokenType::RightParen, "clear() takes no arguments")) {
                    return;
                }

                if (!expect(TokenType::Semicolon, "Expected ';' after clear()")) {
                    return;
                }

                emit(mqrz::Op::DisplayClear, 0, 0, objectToken.line);
                return;
            }

            if (methodName == "show") {
                if (!expect(TokenType::RightParen, "show() takes no arguments")) {
                    return;
                }

                if (!expect(TokenType::Semicolon, "Expected ';' after show()")) {
                    return;
                }

                emit(mqrz::Op::DisplayShow, 0, 0, objectToken.line);
                return;
            }

            if (methodName == "text") {
                if (!check(TokenType::String)) {
                    error(current(), "Expected string literal as first text() argument");
                    return;
                }

                const Token stringToken = advance();

                if (!expect(TokenType::Comma, "Expected ',' after text string")) {
                    return;
                }

                if (!check(TokenType::Number)) {
                    error(current(), "Expected text X coordinate");
                    return;
                }

                uint32_t x = 0;

                if (!parseUnsignedNumber(x)) {
                    return;
                }

                if (!expect(TokenType::Comma, "Expected ',' between text coordinates")) {
                    return;
                }

                if (!check(TokenType::Number)) {
                    error(current(), "Expected text Y coordinate");
                    return;
                }

                uint32_t y = 0;

                if (!parseUnsignedNumber(y)) {
                    return;
                }

                if (!expect(TokenType::RightParen, "Expected ')' after text arguments")) {
                    return;
                }

                if (!expect(TokenType::Semicolon, "Expected ';' after text()")) {
                    return;
                }

                if (x > 255 || y > 255) {
                    error(objectToken, "Text coordinates must be between 0 and 255");
                    return;
                }

                if (program_.strings.size() >= 256) {
                    error(stringToken, "Too many display strings (maximum 256)");
                    return;
                }

                const uint8_t stringIndex =
                        static_cast<uint8_t>(program_.strings.size());

                program_.strings.push_back(stringToken.text);

                const uint16_t coordinates =
                        static_cast<uint16_t>((y << 8) | x);

                emit(
                    mqrz::Op::DisplayText,
                    stringIndex,
                    coordinates,
                    objectToken.line
                );

                return;
            }

            error(previous(), "Unknown display method: " + methodName);
        }

        void parseWrite() {
            const Token statementToken = previous();

            if (!expect(TokenType::LeftParen, "Expected '(' after write")) {
                return;
            }

            std::string pinName;

            if (!expectIdentifier("Expected pin name in write()", pinName)) {
                return;
            }

            if (!expect(TokenType::Comma, "Expected ',' between pin and value")) {
                return;
            }

            std::string valueName;

            if (!expectIdentifier("Expected constant name in write()", valueName)) {
                return;
            }

            if (!expect(TokenType::RightParen, "Expected ')' after write arguments")) {
                return;
            }

            if (!expect(TokenType::Semicolon, "Expected ';' after write statement")) {
                return;
            }

            const auto pinIt = symbols_.find(pinName);

            if (pinIt == symbols_.end() ||
                pinIt->second.kind != SymbolKind::Pin) {
                error(statementToken, "Unknown pin: " + pinName);
                return;
            }

            const auto constantIt = symbols_.find(valueName);

            if (constantIt == symbols_.end() ||
                constantIt->second.kind != SymbolKind::Constant) {
                error(statementToken, "Unknown constant: " + valueName);
                return;
            }

            const uint16_t portId = pinIt->second.index;
            const uint16_t constantIndex = constantIt->second.index;

            // VM semantics:
            // LoadConst: regs[a] = consts[b]
            // WritePin:  staged[a] = regs[b]
            constexpr uint8_t scratchRegister = 0;

            emit(
                mqrz::Op::LoadConst,
                scratchRegister,
                constantIndex,
                statementToken.line
            );

            emit(
                mqrz::Op::WritePin,
                static_cast<uint8_t>(portId),
                scratchRegister,
                statementToken.line
            );
        }

        void parsePause() {
            const Token token = previous();

            if (!expect(TokenType::Semicolon, "Expected ';' after pause")) {
                return;
            }

            emit(mqrz::Op::Pause, 0, 0, token.line);
        }

        bool parseConditionOperand(
            uint8_t targetRegister,
            const Token &ifToken,
            ConditionValueType &valueType,
            bool &isRead
        ) {
            isRead = false;

            // read(INPUT_PIN)
            if (matchIdentifier("read")) {
                if (!expect(
                    TokenType::LeftParen,
                    "Expected '(' after read"
                )) {
                    return false;
                }

                std::string pinName;

                if (!expectIdentifier(
                    "Expected pin name inside read()",
                    pinName
                )) {
                    return false;
                }

                if (!expect(
                    TokenType::RightParen,
                    "Expected ')' after read pin"
                )) {
                    return false;
                }

                const auto pinIt = symbols_.find(pinName);

                if (pinIt == symbols_.end() ||
                    pinIt->second.kind != SymbolKind::Pin) {
                    error(ifToken, "Unknown pin: " + pinName);
                    return false;
                }

                const uint16_t portId = pinIt->second.index;

                if (portId >= program_.pins.size()) {
                    error(ifToken, "Invalid pin reference: " + pinName);
                    return false;
                }

                if (program_.pins[portId].kind != 0) {
                    error(ifToken, "read() requires an input pin: " + pinName);
                    return false;
                }

                emit(
                    mqrz::Op::ReadPin,
                    targetRegister,
                    portId,
                    ifToken.line
                );

                valueType = ConditionValueType::Integer;
                isRead = true;

                return !failed_;
            }

            // Constant operand
            std::string constantName;

            if (!expectIdentifier(
                "Expected constant name or read() condition",
                constantName
            )) {
                return false;
            }

            const auto constantIt = symbols_.find(constantName);

            if (constantIt == symbols_.end() ||
                constantIt->second.kind != SymbolKind::Constant) {
                error(ifToken, "Unknown constant: " + constantName);
                return false;
            }

            const uint16_t constantIndex = constantIt->second.index;

            if (constantIndex >= program_.consts.size()) {
                error(ifToken, "Invalid constant reference: " + constantName);
                return false;
            }

            const auto &constant = program_.consts[constantIndex];

            if (constant.tag == 0) {
                valueType = ConditionValueType::Boolean;
            } else if (constant.tag == 1) {
                valueType = ConditionValueType::Integer;
            } else {
                error(ifToken, "Unsupported constant type: " + constantName);
                return false;
            }

            emit(
                mqrz::Op::LoadConst,
                targetRegister,
                constantIndex,
                ifToken.line
            );

            return !failed_;
        }

        void parseIf() {
            const Token token = previous();

            if (!expect(TokenType::LeftParen, "Expected '(' after if")) {
                return;
            }

            // Optional logical negation.
            const bool negated = match(TokenType::Bang);

            constexpr uint8_t leftRegister = 0;
            constexpr uint8_t rightRegister = 1;

            ConditionValueType leftType;
            bool leftIsRead = false;

            if (!parseConditionOperand(
                leftRegister, token, leftType, leftIsRead)) {
                return;
            }

            // Check whether this is a comparison expression.
            bool hasComparison = false;
            mqrz::Op comparisonOp = mqrz::Op::CmpEq;

            if (!check(TokenType::RightParen)) {
                const Token operatorToken = current();

                switch (operatorToken.type) {
                    case TokenType::EqualEqual:
                        comparisonOp = mqrz::Op::CmpEq;
                        hasComparison = true;
                        break;

                    case TokenType::BangEqual:
                        comparisonOp = mqrz::Op::CmpNe;
                        hasComparison = true;
                        break;

                    case TokenType::Less:
                        comparisonOp = mqrz::Op::CmpLt;
                        hasComparison = true;
                        break;

                    case TokenType::Greater:
                        comparisonOp = mqrz::Op::CmpGt;
                        hasComparison = true;
                        break;

                    case TokenType::LessEqual:
                        comparisonOp = mqrz::Op::CmpLe;
                        hasComparison = true;
                        break;

                    case TokenType::GreaterEqual:
                        comparisonOp = mqrz::Op::CmpGe;
                        hasComparison = true;
                        break;

                    default:
                        break;
                }

                if (!hasComparison) {
                    error(current(), "Expected comparison operator or ')' after condition");
                    return;
                }

                advance();

                if (negated) {
                    error(operatorToken, "Negation before a comparison is not supported");
                    return;
                }

                ConditionValueType rightType;
                bool rightIsRead = false;

                if (!parseConditionOperand(
                    rightRegister, token, rightType, rightIsRead)) {
                    return;
                }

                // Both operands must have compatible types.
                if (leftType != rightType) {
                    error(
                        operatorToken,
                        "Comparison operands must have matching types"
                    );
                    return;
                }

                // Relational comparisons are only supported for integers.
                if (leftType != ConditionValueType::Integer &&
                    comparisonOp != mqrz::Op::CmpEq &&
                    comparisonOp != mqrz::Op::CmpNe) {
                    error(
                        operatorToken,
                        "Ordering comparisons require integer operands"
                    );
                    return;
                }

                emit(
                    comparisonOp,
                    leftRegister,
                    mqrz::packCompareOperands(leftRegister, rightRegister),
                    token.line
                );
            } else if (!leftIsRead &&
                       leftType == ConditionValueType::Integer) {
                error(token, "Standalone if condition must be boolean or read()");
                return;
            }

            if (!expect(
                TokenType::RightParen,
                "Expected ')' after if condition"
            )) {
                return;
            }
            constexpr uint8_t scratchRegister = 0;
            if (negated) {
                /*
                 * Negated condition:
                 *
                 * JmpIfZero -> true branch
                 * Jmp       -> false branch
                 *
                 * This reverses the normal conditional flow
                 * without requiring a NOT opcode.
                 */

                const std::size_t trueJump = program_.code.size();

                emit(
                    mqrz::Op::JmpIfZero,
                    scratchRegister,
                    0,
                    token.line
                );

                const std::size_t falseJump = program_.code.size();

                emit(
                    mqrz::Op::Jmp,
                    0,
                    0,
                    token.line
                );

                // A zero input satisfies the negated condition.
                patchJump(trueJump, program_.code.size(), token);

                if (!parseBlock("if")) {
                    return;
                }

                if (!matchIdentifier("else")) {
                    patchJump(falseJump, program_.code.size(), token);
                    return;
                }

                const std::size_t endJump = program_.code.size();

                emit(
                    mqrz::Op::Jmp,
                    0,
                    0,
                    token.line
                );

                // Nonzero input enters the else branch.
                patchJump(falseJump, program_.code.size(), token);

                if (!parseBlock("else")) {
                    return;
                }

                patchJump(endJump, program_.code.size(), token);
                return;
            }

            // Normal, non-negated conditional.
            const std::size_t conditionalJump = program_.code.size();

            emit(
                mqrz::Op::JmpIfZero,
                scratchRegister,
                0,
                token.line
            );

            if (!parseBlock("if")) {
                return;
            }

            if (!matchIdentifier("else")) {
                patchJump(conditionalJump, program_.code.size(), token);
                return;
            }

            const std::size_t endJump = program_.code.size();

            emit(
                mqrz::Op::Jmp,
                0,
                0,
                token.line
            );

            patchJump(conditionalJump, program_.code.size(), token);

            if (!parseBlock("else")) {
                return;
            }

            patchJump(endJump, program_.code.size(), token);
        }

        bool parseBlock(const std::string &blockName) {
            if (!expect(
                TokenType::LeftBrace,
                "Expected '{' after " + blockName
            )) {
                return false;
            }

            while (!check(TokenType::RightBrace) &&
                   !check(TokenType::End) &&
                   !failed_) {
                parseStatement();
            }

            if (failed_) {
                return false;
            }

            if (!expect(
                TokenType::RightBrace,
                "Expected '}' after " + blockName + " block"
            )) {
                return false;
            }

            return true;
        }

        void patchJump(
            std::size_t instructionIndex,
            std::size_t target,
            const Token &sourceToken
        ) {
            if (target > std::numeric_limits<uint16_t>::max()) {
                error(sourceToken, "Conditional jump target exceeds bytecode range");
                return;
            }

            if (instructionIndex >= program_.code.size()) {
                error(sourceToken, "Invalid conditional jump instruction");
                return;
            }

            program_.code[instructionIndex] = mqrz::packInst(
                static_cast<mqrz::Op>(
                    program_.code[instructionIndex] & 0xFFu
                ),
                static_cast<uint8_t>(
                    (program_.code[instructionIndex] >> 8) & 0xFFu
                ),
                static_cast<uint16_t>(target)
            );
        }

        void parseLoop() {
            const Token token = previous();

            if (!expect(TokenType::LeftBrace, "Expected '{' after loop")) {
                return;
            }

            const std::size_t loopStart = program_.code.size();

            while (!check(TokenType::RightBrace) &&
                   !check(TokenType::End) &&
                   !failed_) {
                parseStatement();
            }

            if (failed_) {
                return;
            }

            if (!expect(TokenType::RightBrace, "Expected '}' after loop body")) {
                return;
            }

            if (loopStart >
                std::numeric_limits<uint16_t>::max()) {
                error(token, "Loop target exceeds bytecode jump range");
                return;
            }

            emit(
                mqrz::Op::Jmp,
                0,
                static_cast<uint16_t>(loopStart),
                token.line
            );
        }

        void parseHalt() {
            const Token token = previous();

            if (!expect(TokenType::Semicolon, "Expected ';' after halt")) {
                return;
            }

            emit(mqrz::Op::Halt, 0, 0, token.line);
        }

        bool parseUnsignedNumber(uint32_t &output) {
            const Token &token = current();

            try {
                std::size_t consumed = 0;
                const unsigned long long value =
                        std::stoull(token.text, &consumed, 10);

                if (consumed != token.text.size() ||
                    value > std::numeric_limits<uint32_t>::max()) {
                    error(token, "Numeric value exceeds uint32 range");
                    return false;
                }

                output = static_cast<uint32_t>(value);
                advance();
                return true;
            } catch (...) {
                error(token, "Invalid numeric value");
                return false;
            }
        }

        void emit(
            mqrz::Op op,
            uint8_t a,
            uint16_t b,
            std::size_t sourceLine
        ) {
            if (program_.code.size() >
                std::numeric_limits<uint16_t>::max()) {
                error(current(), "Program exceeds bytecode instruction limit");
                return;
            }

            program_.code.push_back(mqrz::packInst(op, a, b));
            program_.lines.push_back(
                static_cast<uint32_t>(sourceLine)
            );
        }
    };
} // namespace mqrz::compiler
