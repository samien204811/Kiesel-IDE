#pragma once

#include "kiesel/core/CompilationContext.hpp"
#include "kiesel/quartz/Token.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace kiesel::quartz {
    class QuartzLexer {
    public:
        QuartzLexer(core::CompilationContext &context, core::SourceId sourceId);

        std::vector<Token> tokenize();

    private:
        core::CompilationContext &context;

        const std::string &source;

        core::SourceId sourceId;

        std::size_t position = 0;

        char current() const noexcept;

        char peek(std::size_t distance = 1) const noexcept;

        bool isAtEnd() const noexcept;

        void advance() noexcept;

        bool match(char expected) noexcept;

        void skipWhitespaceAndComments();

        Token scanToken();

        Token makeToken(TokenKind kind, std::size_t start) const;

        Token scanIdentifier();

        Token scanNumber();

        Token scanOperatorOrPunctuation();

        void reportError(std::string message, std::size_t start, std::size_t end);

        bool isIdentifierStart(char character) const noexcept;

        bool isIdentifierPart(char character) const noexcept;

        bool isDigit(char character) const noexcept;
    };
} // namespace kiesel::quartz
