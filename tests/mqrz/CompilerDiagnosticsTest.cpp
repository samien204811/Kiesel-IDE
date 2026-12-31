//
// Created by Samien Shrestha on 31/12/2026.
//

#include "mqrz/compiler/MqrzCompiler.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        std::exit(1);
    }
}

void testUnknownPin() {
    mqrz::compiler::Compiler compiler;

    const auto result = compiler.compile(R"(
        pin LED = output(2);
        write(UNKNOWN, 1);
    )");

    require(!result.success, "Unknown pin should be rejected");
    require(!result.diagnostics.empty(),
            "Unknown pin should produce a diagnostic");
}

void testInvalidConditionType() {
    mqrz::compiler::Compiler compiler;

    const auto result = compiler.compile(R"(
        const int VALUE = 1;

        if (VALUE) {
            halt;
        }
    )");

    require(!result.success,
            "Integer condition should be rejected");
    require(!result.diagnostics.empty(),
            "Invalid condition should produce a diagnostic");
}

void testOutputPinCannotBeRead() {
    mqrz::compiler::Compiler compiler;

    const auto result = compiler.compile(R"(
        pin LED = output(2);

        if (read(LED)) {
            halt;
        }
    )");

    require(!result.success,
            "Reading an output pin should be rejected");
    require(!result.diagnostics.empty(),
            "Invalid pin read should produce a diagnostic");
}

void testUnknownInputPin() {
    mqrz::compiler::Compiler compiler;

    const auto result = compiler.compile(R"(
        if (read(BUTTON)) {
            halt;
        }
    )");

    require(!result.success,
            "Unknown input pin should be rejected");
    require(!result.diagnostics.empty(),
            "Unknown input should produce a diagnostic");
}

void testCompilerRecoversAfterFailure() {
    mqrz::compiler::Compiler compiler;

    const auto invalid = compiler.compile(R"(
        write(UNKNOWN, 1);
    )");

    require(!invalid.success,
            "Invalid source should fail compilation");

    const auto valid = compiler.compile(R"(
        const bool ENABLED = true;
        halt;
    )");

    require(valid.success,
            "Compiler should compile valid source after a failure");
    require(valid.diagnostics.empty(),
            "Successful compilation should not retain old diagnostics");
}

} // namespace

int main() {
    testUnknownPin();
    testInvalidConditionType();
    testOutputPinCannotBeRead();
    testUnknownInputPin();
    testCompilerRecoversAfterFailure();

    std::cout << "All MQrz compiler diagnostics tests passed.\n";
    return 0;
}