#include "kiesel/quartz/QuartzLexer.hpp"

#include <cctype>
#include <utility>

namespace kiesel::quartz {
    QuartzLexer::QuartzLexer(core::CompilationContext &compilationContext, core::SourceId id)
        : context(compilationContext)
          , source(context.getSourceManager().getSource(id))
          , sourceId(id) {
    }

    char QuartzLexer::current() const noexcept {
        if (isAtEnd()) {
            return '\0';
        }

        return source[position];
    }

    char QuartzLexer::peek(std::size_t distance) const noexcept {
        const std::size_t index = position + distance;

        if (index >= source.size()) {
            return '\0';
        }

        return source[index];
    }

    bool QuartzLexer::isAtEnd() const noexcept {
        return position >= source.size();
    }

    void QuartzLexer::advance() noexcept {
        if (!isAtEnd()) {
            ++position;
        }
    }

    bool QuartzLexer::match(char expected) noexcept {
        if (isAtEnd() || current() != expected) {
            return false;
        }

        advance();

        return true;
    }

    bool QuartzLexer::isIdentifierStart(char character) const noexcept {
        const unsigned char value = static_cast<unsigned char>(character);

        return std::isalpha(value) || character == '_';
    }

    bool QuartzLexer::isIdentifierPart(char character) const noexcept {
        const unsigned char value = static_cast<unsigned char>(character);

        return std::isalnum(value) || character == '_';
    }

    bool QuartzLexer::isDigit(char character) const noexcept {
        const unsigned char value = static_cast<unsigned char>(character);

        return std::isdigit(value) != 0;
    }

    void QuartzLexer::skipWhitespaceAndComments() {
        while (!isAtEnd()) {
            const char character = current();

            if (std::isspace(static_cast<unsigned char>(character))) {
                advance();
                continue;
            }

            // Single-line comments: //
            if (character == '/' && peek() == '/') {
                while (!isAtEnd() && current() != '\n') {
                    advance();
                }

                continue;
            }

            // Block comments: /* ... */
            if (character == '/' && peek() == '*') {
                const std::size_t start = position;

                advance();
                advance();

                bool terminated = false;

                while (!isAtEnd()) {
                    if (current() == '*' && peek() == '/') {
                        advance();
                        advance();

                        terminated = true;
                        break;
                    }

                    advance();
                }

                if (!terminated) {
                    reportError("Unterminated block comment.", start, position);
                }

                continue;
            }

            break;
        }
    }

    Token QuartzLexer::makeToken(TokenKind kind, std::size_t start) const {
        const auto &manager = context.getSourceManager();

        const auto begin = manager.getLocation(sourceId, static_cast<std::uint32_t>(start));

        const auto end = manager.getLocation(sourceId, static_cast<std::uint32_t>(position));

        return Token{kind, source.substr(start, position - start), {begin, end}};
    }

    void QuartzLexer::reportError(std::string message, std::size_t start, std::size_t end) {
        const auto &manager = context.getSourceManager();

        const auto location = manager.getLocation(sourceId, static_cast<std::uint32_t>(start));

        context.getDiagnostics().error("E0001", std::move(message), location);

        // The primary diagnostic location identifies the offending
        // character. The end offset is reserved for future range labels.
        (void) end;
    }

    Token QuartzLexer::scanIdentifier() {
        const std::size_t start = position;

        while (isIdentifierPart(current())) {
            advance();
        }

        const std::string_view text(source.data() + start, position - start);

        TokenKind kind = TokenKind::Identifier;

        if (text == "module")
            kind = TokenKind::KwModule;
        else if (text == "int")
            kind = TokenKind::KwInt;
        else if (text == "loop")
            kind = TokenKind::KwLoop;
        else if (text == "next")
            kind = TokenKind::KwNext;
        else if (text == "if")
            kind = TokenKind::KwIf;
        else if (text == "else")
            kind = TokenKind::KwElse;
        else if (text == "pause")
            kind = TokenKind::KwPause;
        else if (text == "emit")
            kind = TokenKind::KwEmit;
        else if (text == "or")
            kind = TokenKind::KwOr;


        return makeToken(kind, start);
    }

    Token QuartzLexer::scanNumber() {
        const std::size_t start = position;

        while (isDigit(current())) {
            advance();
        }

        return makeToken(TokenKind::IntegerLiteral, start);
    }

    Token QuartzLexer::scanOperatorOrPunctuation() {
        const std::size_t start = position;

        const char character = current();

        advance();

        switch (character) {
            case '+':
                return makeToken(TokenKind::Plus, start);

            case '-':
                return makeToken(TokenKind::Minus, start);

            case '*':
                return makeToken(TokenKind::Star, start);

            case '/':
                return makeToken(TokenKind::Slash, start);

            case '%':
                return makeToken(TokenKind::Percent, start);

            case '=':
                return makeToken(match('=') ? TokenKind::Equal : TokenKind::Assign, start);

            case '!':
                return makeToken(match('=') ? TokenKind::NotEqual : TokenKind::LogicalNot, start);

            case '<':
                return makeToken(match('=') ? TokenKind::LessEqual : TokenKind::Less, start);

            case '>':
                return makeToken(match('=') ? TokenKind::GreaterEqual : TokenKind::Greater, start);

            case '&':
                if (match('&')) {
                    return makeToken(TokenKind::LogicalAnd, start);
                }
                break;

            case '|':
                if (match('|')) {
                    return makeToken(TokenKind::Parallel, start);
                }
                break;

            case '(':
                return makeToken(TokenKind::LeftParen, start);

            case ')':
                return makeToken(TokenKind::RightParen, start);

            case '{':
                return makeToken(TokenKind::LeftBrace, start);

            case '}':
                return makeToken(TokenKind::RightBrace, start);

            case ';':
                return makeToken(TokenKind::Semicolon, start);

            case ',':
                return makeToken(TokenKind::Comma, start);
        }

        reportError("Unexpected character in Quartz source.", start, position);

        return makeToken(TokenKind::Invalid, start);
    }

    Token QuartzLexer::scanToken() {
        if (isIdentifierStart(current())) {
            return scanIdentifier();
        }

        if (isDigit(current())) {
            return scanNumber();
        }

        return scanOperatorOrPunctuation();
    }

    std::vector<Token> QuartzLexer::tokenize() {
        std::vector<Token> tokens;

        while (true) {
            skipWhitespaceAndComments();

            if (isAtEnd()) {
                break;
            }

            const std::size_t previousPosition = position;

            tokens.push_back(scanToken());

            // Defensive progress guarantee.
            if (position == previousPosition) {
                advance();
            }
        }

        const auto endLocation = context.getSourceManager().getLocation(sourceId,
                                                                        static_cast<std::uint32_t>(
                                                                            position));

        tokens.push_back(Token{TokenKind::EndOfFile, "", {endLocation, endLocation}});

        return tokens;
    }
} // namespace kiesel::quartz
