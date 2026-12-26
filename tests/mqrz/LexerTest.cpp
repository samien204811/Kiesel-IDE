#include "mqrz/compiler/MqrzLexer.hpp"

#include <cassert>
#include <iostream>
#include <vector>

int main() {
    const std::string source = R"(
        // Output declaration
        pin LED = output(2);

        const int HIGH = 1;

        loop {
            write(LED, HIGH);
            pause;
        }
    )";

    mqrz::compiler::Lexer lexer(source);

    std::vector<mqrz::compiler::Token> tokens;
    std::vector<mqrz::compiler::Diagnostic> diagnostics;

    const bool success = lexer.tokenize(tokens, diagnostics);

    if (!success) {
        for (const auto &diagnostic: diagnostics) {
            std::cerr
                    << diagnostic.line << ":"
                    << diagnostic.column << ": "
                    << diagnostic.message << '\n';
        }

        return 1;
    }

    for (const auto &token: tokens) {
        std::cout
                << token.line << ":"
                << token.column << "  "
                << token.text << '\n';
    }

    assert(!tokens.empty());
    assert(tokens.back().type == mqrz::compiler::TokenType::End);

    std::cout << "\nLexer test passed.\n";
    return 0;
}
