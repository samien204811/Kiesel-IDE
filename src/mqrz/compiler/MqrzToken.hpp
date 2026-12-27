#pragma once

#include <cstddef>
#include <string>

namespace mqrz::compiler {
    enum class TokenType {
        End,
        Identifier,
        Number,
        String,

        LeftBrace,
        RightBrace,
        LeftParen,
        RightParen,

        Equal,
        EqualEqual,

        Bang,
        BangEqual,

        Less,
        LessEqual,
        Greater,
        GreaterEqual,

        Semicolon,
        Comma,
        Dot,

        Halt
    };

    struct Token {
        TokenType type = TokenType::End;
        std::string text;

        std::size_t line = 1;
        std::size_t column = 1;
    };

    struct Diagnostic {
        std::size_t line = 1;
        std::size_t column = 1;
        std::string message;
    };
} // namespace mqrz::compiler
