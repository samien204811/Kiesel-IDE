#include "kiesel/quartz/TokenKind.hpp"

namespace kiesel::quartz {
    std::string_view tokenKindName(TokenKind kind) noexcept {
        switch (kind) {
            case TokenKind::Invalid:
                return "Invalid";
            case TokenKind::EndOfFile:
                return "EndOfFile";

            case TokenKind::Identifier:
                return "Identifier";
            case TokenKind::IntegerLiteral:
                return "IntegerLiteral";

            case TokenKind::KwModule:
                return "module";
            case TokenKind::KwInt:
                return "int";
            case TokenKind::KwLoop:
                return "loop";
            case TokenKind::KwNext:
                return "next";
            case TokenKind::KwIf:
                return "if";
            case TokenKind::KwElse:
                return "else";
            case TokenKind::KwPause:
                return "pause";
            case TokenKind::KwEmit:
                return "emit";
            case TokenKind::KwOr:
                return "or";

            case TokenKind::Plus:
                return "+";
            case TokenKind::Minus:
                return "-";
            case TokenKind::Star:
                return "*";
            case TokenKind::Slash:
                return "/";
            case TokenKind::Percent:
                return "%";

            case TokenKind::Assign:
                return "=";
            case TokenKind::Equal:
                return "==";
            case TokenKind::NotEqual:
                return "!=";
            case TokenKind::Less:
                return "<";
            case TokenKind::LessEqual:
                return "<=";
            case TokenKind::Greater:
                return ">";
            case TokenKind::GreaterEqual:
                return ">=";

            case TokenKind::LogicalAnd:
                return "&&";
            case TokenKind::LogicalOr:
                return "||";

            case TokenKind::Parallel:
                return "||";
            case TokenKind::LogicalNot:
                return "!";

            case TokenKind::LeftParen:
                return "(";
            case TokenKind::RightParen:
                return ")";
            case TokenKind::LeftBrace:
                return "{";
            case TokenKind::RightBrace:
                return "}";
            case TokenKind::Semicolon:
                return ";";
            case TokenKind::Comma:
                return ",";
        }

        return "Unknown";
    }
} // namespace kiesel::quartz
