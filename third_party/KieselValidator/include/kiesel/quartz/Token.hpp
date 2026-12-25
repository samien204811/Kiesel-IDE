#pragma once

#include "kiesel/core/SourceLocation.hpp"
#include "kiesel/quartz/TokenKind.hpp"

#include <string>

namespace kiesel::quartz {
    struct Token {
        TokenKind kind = TokenKind::Invalid;

        std::string lexeme;

        core::SourceRange range;

        bool is(TokenKind expected) const noexcept { return kind == expected; }

        bool isValid() const noexcept { return kind != TokenKind::Invalid; }

        bool isEndOfFile() const noexcept { return kind == TokenKind::EndOfFile; }
    };
} // namespace kiesel::quartz
