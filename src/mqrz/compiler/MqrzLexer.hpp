#pragma once

#include "MqrzToken.hpp"

#include <cctype>
#include <string>
#include <vector>

namespace mqrz::compiler {
    class Lexer {
    public:
        explicit Lexer(const std::string &source)
            : source_(source) {
        }

        bool tokenize(
            std::vector<Token> &tokens,
            std::vector<Diagnostic> &diagnostics
        ) {
            tokens.clear();
            diagnostics.clear();

            while (!isAtEnd()) {
                skipWhitespaceAndComments();

                if (isAtEnd()) {
                    break;
                }

                const std::size_t startLine = line_;
                const std::size_t startColumn = column_;
                const char c = advance();

                if (isAlpha(c) || c == '_') {
                    scanIdentifier(tokens, startLine, startColumn);
                } else if (std::isdigit(static_cast<unsigned char>(c))) {
                    scanNumber(tokens, startLine, startColumn);
                } else if (c == '"') {
                    scanString(tokens, diagnostics, startLine, startColumn);
                } else {
                    TokenType type;
                    std::string text(1, c);

                    switch (c) {
                        case '{':
                            type = TokenType::LeftBrace;
                            break;

                        case '}':
                            type = TokenType::RightBrace;
                            break;

                        case '(':
                            type = TokenType::LeftParen;
                            break;

                        case ')':
                            type = TokenType::RightParen;
                            break;

                        case '=':
                            if (peek() == '=') {
                                advance();
                                type = TokenType::EqualEqual;
                                text = "==";
                            } else {
                                type = TokenType::Equal;
                            }
                            break;

                        case '!':
                            if (peek() == '=') {
                                advance();
                                type = TokenType::BangEqual;
                                text = "!=";
                            } else {
                                type = TokenType::Bang;
                            }
                            break;

                        case '<':
                            if (peek() == '=') {
                                advance();
                                type = TokenType::LessEqual;
                                text = "<=";
                            } else {
                                type = TokenType::Less;
                            }
                            break;

                        case '>':
                            if (peek() == '=') {
                                advance();
                                type = TokenType::GreaterEqual;
                                text = ">=";
                            } else {
                                type = TokenType::Greater;
                            }
                            break;

                        case ';':
                            type = TokenType::Semicolon;
                            break;

                        case ',':
                            type = TokenType::Comma;
                            break;

                        case '.':
                            type = TokenType::Dot;
                            break;

                        default:
                            diagnostics.push_back({
                                startLine,
                                startColumn,
                                std::string("Unexpected character '") + c + "'"
                            });
                            continue;
                    }

                    tokens.push_back({
                        type,
                        text,
                        startLine,
                        startColumn
                    });
                }
            }

            tokens.push_back({
                TokenType::End,
                "",
                line_,
                column_
            });

            return diagnostics.empty();
        }

    private:
        const std::string &source_;

        std::size_t position_ = 0;
        std::size_t line_ = 1;
        std::size_t column_ = 1;

        bool isAtEnd() const {
            return position_ >= source_.size();
        }

        char peek(std::size_t offset = 0) const {
            const std::size_t index = position_ + offset;

            if (index >= source_.size()) {
                return '\0';
            }

            return source_[index];
        }

        char advance() {
            const char c = source_[position_++];

            if (c == '\n') {
                ++line_;
                column_ = 1;
            } else {
                ++column_;
            }

            return c;
        }

        static bool isAlpha(char c) {
            return std::isalpha(static_cast<unsigned char>(c)) != 0;
        }

        void skipWhitespaceAndComments() {
            while (!isAtEnd()) {
                const char c = peek();

                if (std::isspace(static_cast<unsigned char>(c))) {
                    advance();
                    continue;
                }

                // Single-line comment: // ...
                if (c == '/' && peek(1) == '/') {
                    while (!isAtEnd() && peek() != '\n') {
                        advance();
                    }
                    continue;
                }

                // Multi-line comment: /* ... */
                if (c == '/' && peek(1) == '*') {
                    const std::size_t commentLine = line_;
                    const std::size_t commentColumn = column_;

                    advance();
                    advance();

                    bool closed = false;

                    while (!isAtEnd()) {
                        if (peek() == '*' && peek(1) == '/') {
                            advance();
                            advance();
                            closed = true;
                            break;
                        }

                        advance();
                    }

                    if (!closed) {
                        // The unterminated comment is reported by tokenize().
                        unterminatedComment_ = true;
                        unterminatedLine_ = commentLine;
                        unterminatedColumn_ = commentColumn;
                    }

                    continue;
                }

                break;
            }
        }

        void scanIdentifier(
            std::vector<Token> &tokens,
            std::size_t startLine,
            std::size_t startColumn
        ) {
            const std::size_t start = position_ - 1;

            while (isAlpha(peek()) ||
                   std::isdigit(static_cast<unsigned char>(peek())) ||
                   peek() == '_') {
                advance();
            }

            tokens.push_back({
                TokenType::Identifier,
                source_.substr(start, position_ - start),
                startLine,
                startColumn
            });
        }

        void scanNumber(
            std::vector<Token> &tokens,
            std::size_t startLine,
            std::size_t startColumn
        ) {
            const std::size_t start = position_ - 1;

            while (std::isdigit(static_cast<unsigned char>(peek()))) {
                advance();
            }

            tokens.push_back({
                TokenType::Number,
                source_.substr(start, position_ - start),
                startLine,
                startColumn
            });
        }

        void scanString(
            std::vector<Token> &tokens,
            std::vector<Diagnostic> &diagnostics,
            std::size_t startLine,
            std::size_t startColumn
        ) {
            std::string value;
            bool closed = false;

            while (!isAtEnd()) {
                const char c = advance();

                if (c == '"') {
                    closed = true;
                    break;
                }

                if (c == '\n') {
                    diagnostics.push_back({
                        startLine,
                        startColumn,
                        "Unterminated string literal"
                    });
                    return;
                }

                if (c == '\\') {
                    if (isAtEnd()) {
                        break;
                    }

                    const char escaped = advance();

                    switch (escaped) {
                        case '"':
                            value += '"';
                            break;

                        case '\\':
                            value += '\\';
                            break;

                        case 'n':
                            value += '\n';
                            break;

                        case 't':
                            value += '\t';
                            break;

                        default:
                            diagnostics.push_back({
                                line_,
                                column_ - 1,
                                std::string("Unsupported escape sequence '\\") +
                                escaped + "'"
                            });
                            return;
                    }

                    continue;
                }

                value += c;
            }

            if (!closed) {
                diagnostics.push_back({
                    startLine,
                    startColumn,
                    "Unterminated string literal"
                });
                return;
            }

            tokens.push_back({
                TokenType::String,
                value,
                startLine,
                startColumn
            });
        }

        bool unterminatedComment_ = false;
        std::size_t unterminatedLine_ = 1;
        std::size_t unterminatedColumn_ = 1;

    public:
        bool hasUnterminatedComment() const {
            return unterminatedComment_;
        }

        Diagnostic unterminatedCommentDiagnostic() const {
            return {
                unterminatedLine_,
                unterminatedColumn_,
                "Unterminated block comment"
            };
        }
    };
} // namespace mqrz::compiler
