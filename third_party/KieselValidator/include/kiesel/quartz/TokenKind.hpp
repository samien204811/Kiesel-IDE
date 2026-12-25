#pragma once

#include <string_view>

namespace kiesel::quartz {
    enum class TokenKind {
        // Special tokens
        Invalid,
        EndOfFile,

        // Identifiers and literals
        Identifier,
        IntegerLiteral,

        // Keywords
        KwModule,
        KwInt,
        KwLoop,
        KwNext,
        KwIf,
        KwElse,
        KwPause,
        KwEmit,
        KwOr,

        // Arithmetic operators
        Plus,
        Minus,
        Star,
        Slash,
        Percent,

        // Assignment and comparison
        Assign,
        Equal,
        NotEqual,
        Less,
        LessEqual,
        Greater,
        GreaterEqual,

        // Logical operators
        LogicalAnd,
        LogicalOr,
        LogicalNot,

        // Delimiters
        LeftParen,
        RightParen,
        LeftBrace,
        RightBrace,
        Semicolon,
        Comma,

        // Process composition
        Parallel,
    };

    std::string_view tokenKindName(TokenKind kind) noexcept;
} // namespace kiesel::quartz
