#include "kiesel/core/CompilationContext.hpp"
#include "kiesel/quartz/QuartzLexer.hpp"
#include "kiesel/quartz/Parser.hpp"
#include "kiesel/quartz/SemanticAnalyzer.hpp"
#include "kiesel/quartz/MacrostepAssignmentAnalyzer.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <utility>

int main(int argc, char *argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: KieselValidator <source.qrz>\n";
        return 2;
    }

    const std::string filename = argv[1];

    std::ifstream input(filename, std::ios::binary);

    if (!input) {
        std::cerr << "Error: cannot open file: "
                << filename << '\n';
        return 3;
    }

    std::string source{
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>()
    };

    if (input.bad()) {
        std::cerr << "Error: failed to read file: "
                << filename << '\n';
        return 3;
    }

    kiesel::core::CompilationContext context;

    const auto sourceId =
            context.getSourceManager().addSource(
                filename,
                std::move(source)
            );

    // 1. Lexical analysis
    kiesel::quartz::QuartzLexer lexer(context, sourceId);
    const auto tokens = lexer.tokenize();

    if (context.hasErrors()) {
        std::cerr << context.getDiagnostics().formatAll();
        return 1;
    }

    // 2. Syntax analysis
    kiesel::quartz::Parser parser(context, tokens);
    auto program = parser.parseProgram();

    if (!program || context.hasErrors()) {
        std::cerr << context.getDiagnostics().formatAll();
        return 1;
    }

    // 3. Semantic analysis
    kiesel::quartz::SemanticAnalyzer semanticAnalyzer(context);

    if (!semanticAnalyzer.analyze(*program) || context.hasErrors()) {
        std::cerr << context.getDiagnostics().formatAll();
        return 1;
    }

    // 4. Macrostep assignment analysis
    kiesel::quartz::MacrostepAssignmentAnalyzer assignmentAnalyzer(context);

    if (!assignmentAnalyzer.analyze(*program) || context.hasErrors()) {
        std::cerr << context.getDiagnostics().formatAll();
        return 1;
    }

    // Report warnings, if any.
    const auto &diagnostics = context.getDiagnostics();

    if (!diagnostics.getDiagnostics().empty()) {
        std::cout << diagnostics.formatAll();
    }

    std::cout << "\nValidation successful.\n";

    return 0;
}
