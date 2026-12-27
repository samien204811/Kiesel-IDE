#include "mqrz/compiler/MqrzLexer.hpp"

#include <cassert>
#include <iostream>
#include <vector>

using mqrz::compiler::Lexer;
using mqrz::compiler::Token;
using mqrz::compiler::TokenType;
using mqrz::compiler::Diagnostic;

static void testExistingSyntax() {
    const std::string source = R"(
        // Output declaration
        pin LED = output(2);

        const int HIGH = 1;

        loop {
            write(LED, HIGH);
            pause;
        }
    )";

    Lexer lexer(source);

    std::vector<Token> tokens;
    std::vector<Diagnostic> diagnostics;

    const bool success = lexer.tokenize(tokens, diagnostics);

    if (!success) {
        for (const auto &diagnostic: diagnostics) {
            std::cerr
                    << diagnostic.line << ":"
                    << diagnostic.column << ": "
                    << diagnostic.message << '\n';
        }
    }

    assert(success);
    assert(!tokens.empty());
    assert(tokens.back().type == TokenType::End);

    bool foundDeclarationEqual = false;

    for (const auto &token: tokens) {
        if (token.text == "=") {
            assert(token.type == TokenType::Equal);
            foundDeclarationEqual = true;
        }
    }

    assert(foundDeclarationEqual);
}

static void testComparisonOperators() {
    const std::string source = "== != < <= > >=";

    Lexer lexer(source);

    std::vector<Token> tokens;
    std::vector<Diagnostic> diagnostics;

    assert(lexer.tokenize(tokens, diagnostics));
    assert(diagnostics.empty());

    const std::vector<TokenType> expectedTypes = {
        TokenType::EqualEqual,
        TokenType::BangEqual,
        TokenType::Less,
        TokenType::LessEqual,
        TokenType::Greater,
        TokenType::GreaterEqual,
        TokenType::End
    };

    const std::vector<std::string> expectedText = {
        "==", "!=", "<", "<=", ">", ">=", ""
    };

    assert(tokens.size() == expectedTypes.size());

    for (std::size_t i = 0; i < expectedTypes.size(); ++i) {
        assert(tokens[i].type == expectedTypes[i]);
        assert(tokens[i].text == expectedText[i]);
    }

    // Verify source positions.
    assert(tokens[0].line == 1 && tokens[0].column == 1);
    assert(tokens[1].line == 1 && tokens[1].column == 4);
    assert(tokens[2].line == 1 && tokens[2].column == 7);
    assert(tokens[3].line == 1 && tokens[3].column == 9);
    assert(tokens[4].line == 1 && tokens[4].column == 12);
    assert(tokens[5].line == 1 && tokens[5].column == 14);
}

static void testSingleCharacterOperators() {
    const std::string source = "= ! < >";

    Lexer lexer(source);

    std::vector<Token> tokens;
    std::vector<Diagnostic> diagnostics;

    assert(lexer.tokenize(tokens, diagnostics));
    assert(tokens.size() == 5);

    assert(tokens[0].type == TokenType::Equal);
    assert(tokens[1].type == TokenType::Bang);
    assert(tokens[2].type == TokenType::Less);
    assert(tokens[3].type == TokenType::Greater);
    assert(tokens[4].type == TokenType::End);
}

static void testStringLiterals() {
    const std::string source = R"(
        "Hello, MQrz!"
        "KieselIDE"
        "Display ready"
    )";

    Lexer lexer(source);

    std::vector<Token> tokens;
    std::vector<Diagnostic> diagnostics;

    assert(lexer.tokenize(tokens, diagnostics));
    assert(diagnostics.empty());

    assert(tokens.size() == 4);

    assert(tokens[0].type == TokenType::String);
    assert(tokens[0].text == "Hello, MQrz!");

    assert(tokens[1].type == TokenType::String);
    assert(tokens[1].text == "KieselIDE");

    assert(tokens[2].type == TokenType::String);
    assert(tokens[2].text == "Display ready");

    assert(tokens[3].type == TokenType::End);
}

static void testStringEscapes() {
    const std::string source = R"("Quote: \" Backslash: \\ Newline: \n Tab: \t")";

    Lexer lexer(source);

    std::vector<Token> tokens;
    std::vector<Diagnostic> diagnostics;

    assert(lexer.tokenize(tokens, diagnostics));
    assert(diagnostics.empty());

    assert(tokens.size() == 2);
    assert(tokens[0].type == TokenType::String);

    const std::string expected =
            "Quote: \" Backslash: \\ Newline: \n Tab: \t";

    assert(tokens[0].text == expected);
}

static void testMemberAccess() {
    const std::string source =
            "OLED.clear(); OLED.text(\"Hello\", 0, 0); OLED.show();";

    Lexer lexer(source);

    std::vector<Token> tokens;
    std::vector<Diagnostic> diagnostics;

    assert(lexer.tokenize(tokens, diagnostics));
    assert(diagnostics.empty());

    const std::vector<TokenType> expected = {
        TokenType::Identifier,
        TokenType::Dot,
        TokenType::Identifier,
        TokenType::LeftParen,
        TokenType::RightParen,
        TokenType::Semicolon,

        TokenType::Identifier,
        TokenType::Dot,
        TokenType::Identifier,
        TokenType::LeftParen,
        TokenType::String,
        TokenType::Comma,
        TokenType::Number,
        TokenType::Comma,
        TokenType::Number,
        TokenType::RightParen,
        TokenType::Semicolon,

        TokenType::Identifier,
        TokenType::Dot,
        TokenType::Identifier,
        TokenType::LeftParen,
        TokenType::RightParen,
        TokenType::Semicolon,

        TokenType::End
    };

    assert(tokens.size() == expected.size());

    for (std::size_t i = 0; i < expected.size(); ++i) {
        assert(tokens[i].type == expected[i]);
    }

    assert(tokens[10].text == "Hello");
}

static void testInvalidStrings() {
    {
        const std::string source = "\"unterminated";

        Lexer lexer(source);

        std::vector<Token> tokens;
        std::vector<Diagnostic> diagnostics;

        assert(!lexer.tokenize(tokens, diagnostics));
        assert(!diagnostics.empty());
        assert(diagnostics[0].message == "Unterminated string literal");
    }

    {
        const std::string source = R"("unsupported \q escape")";

        Lexer lexer(source);

        std::vector<Token> tokens;
        std::vector<Diagnostic> diagnostics;

        assert(!lexer.tokenize(tokens, diagnostics));
        assert(!diagnostics.empty());
        assert(diagnostics[0].message.find(
            "Unsupported escape sequence"
        ) != std::string::npos);
    }
}

int main() {
    testExistingSyntax();
    testComparisonOperators();
    testSingleCharacterOperators();

    testStringLiterals();
    testStringEscapes();
    testMemberAccess();
    testInvalidStrings();

    std::cout << "All lexer tests passed.\n";
    return 0;
}
