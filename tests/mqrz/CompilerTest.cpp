#include "mqrz/compiler/MqrzCompiler.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

static mqrz::Op opcode(uint32_t instruction) {
    return static_cast<mqrz::Op>(instruction & 0xFFu);
}

static uint8_t operandA(uint32_t instruction) {
    return static_cast<uint8_t>((instruction >> 8) & 0xFFu);
}

static uint16_t operandB(uint32_t instruction) {
    return static_cast<uint16_t>((instruction >> 16) & 0xFFFFu);
}

static void testDisplayCompilation() {
    mqrz::compiler::Compiler compiler;

    const auto result = compiler.compile(R"(
        display OLED = ssd1306(128, 64);

        OLED.clear();
        OLED.text("Hello, MQrz!", 0, 0);
        OLED.text("KieselIDE", 0, 16);
        OLED.show();

        halt;
    )");

    if (!result.success) {
        for (const auto &diagnostic: result.diagnostics) {
            std::cerr
                    << diagnostic.line << ":"
                    << diagnostic.column << ": "
                    << diagnostic.message << '\n';
        }
    }

    assert(result.success);

    const auto &program = result.program;

    assert(program.pins.empty());
    assert(program.strings.size() == 2);
    assert(program.strings[0] == "Hello, MQrz!");
    assert(program.strings[1] == "KieselIDE");

    assert(program.code.size() == 7);
    assert(program.lines.size() == program.code.size());

    assert(opcode(program.code[5]) == mqrz::Op::Halt);
    assert(opcode(program.code[6]) == mqrz::Op::Halt);

    // DisplayInit: 128 x 64.
    assert(opcode(program.code[0]) == mqrz::Op::DisplayInit);
    assert(operandA(program.code[0]) == 128);
    assert(operandB(program.code[0]) == 64);

    // DisplayClear.
    assert(opcode(program.code[1]) == mqrz::Op::DisplayClear);

    // DisplayText: string 0, coordinates (0, 0).
    assert(opcode(program.code[2]) == mqrz::Op::DisplayText);
    assert(operandA(program.code[2]) == 0);
    assert(operandB(program.code[2]) == 0);

    // DisplayText: string 1, coordinates (0, 16).
    assert(opcode(program.code[3]) == mqrz::Op::DisplayText);
    assert(operandA(program.code[3]) == 1);
    assert(operandB(program.code[3]) == 0x1000);

    // DisplayShow.
    assert(opcode(program.code[4]) == mqrz::Op::DisplayShow);

    // MQB v2 must preserve the string table.
    const auto bytes = mqrz::serialize(program);

    assert(!bytes.empty());

    const uint16_t version = static_cast<uint16_t>(
        bytes[4] |
        (static_cast<uint16_t>(bytes[5]) << 8)
    );

    assert(version == mqrz::kMqbVersion2);

    std::cout << "[PASS] OLED display compilation\n";
}

static void testInvalidDisplayPrograms() {
    mqrz::compiler::Compiler compiler;

    // Zero display width.
    assert(!compiler.compile(R"(
        display OLED = ssd1306(0, 64);
    )").success);

    // Unsupported display dimensions.
    assert(!compiler.compile(R"(
        display OLED = ssd1306(128, 256);
    )").success);

    // Duplicate display declaration.
    assert(!compiler.compile(R"(
        display OLED = ssd1306(128, 64);
        display SCREEN = ssd1306(128, 64);
    )").success);

    // Unknown display.
    assert(!compiler.compile(R"(
        UNKNOWN.clear();
    )").success);

    // Unknown display method.
    assert(!compiler.compile(R"(
        display OLED = ssd1306(128, 64);
        OLED.refresh();
    )").success);

    // Invalid text coordinate.
    assert(!compiler.compile(R"(
        display OLED = ssd1306(128, 64);
        OLED.text("Invalid", 256, 0);
    )").success);

    // Wrong number of clear() arguments.
    assert(!compiler.compile(R"(
        display OLED = ssd1306(128, 64);
        OLED.clear(1);
    )").success);

    std::cout << "[PASS] Invalid OLED programs rejected\n";
}

int main() {
    testDisplayCompilation();
    testInvalidDisplayPrograms();

    const std::string source = R"(
        // Declare an output pin.
        pin LED = output(2);

        const int HIGH = 1;
        const int LOW = 0;

        loop {
            write(LED, HIGH);
            pause;

            write(LED, LOW);
            pause;
        }
    )";

    mqrz::compiler::Compiler compiler;
    auto result = compiler.compile(source);

    if (!result.success) {
        for (const auto &diagnostic: result.diagnostics) {
            std::cerr
                    << diagnostic.line << ":"
                    << diagnostic.column << ": "
                    << diagnostic.message << '\n';
        }

        return 1;
    }

    const auto &program = result.program;

    assert(program.pins.size() == 1);
    assert(program.pins[0].portId == 0);
    assert(program.pins[0].kind == 1);
    assert(program.pins[0].gpio == 2);

    assert(program.consts.size() == 2);
    assert(program.consts[0].value == 1);
    assert(program.consts[1].value == 0);

    assert(program.code.size() == 8);
    assert(program.lines.size() == program.code.size());

    // Load HIGH into register 0.
    assert(opcode(program.code[0]) == mqrz::Op::LoadConst);
    assert(operandA(program.code[0]) == 0);
    assert(operandB(program.code[0]) == 0);

    // Write register 0 to pin 0.
    assert(opcode(program.code[1]) == mqrz::Op::WritePin);
    assert(operandA(program.code[1]) == 0);
    assert(operandB(program.code[1]) == 0);

    // Pause.
    assert(opcode(program.code[2]) == mqrz::Op::Pause);

    // Load LOW into register 0.
    assert(opcode(program.code[3]) == mqrz::Op::LoadConst);
    assert(operandB(program.code[3]) == 1);

    // Write LOW.
    assert(opcode(program.code[4]) == mqrz::Op::WritePin);

    // Pause.
    assert(opcode(program.code[5]) == mqrz::Op::Pause);

    // Jump to the beginning of the loop.
    assert(opcode(program.code[6]) == mqrz::Op::Jmp);
    assert(operandB(program.code[6]) == 0);

    // Implicit program termination.
    assert(opcode(program.code[7]) == mqrz::Op::Halt);

    // Verify that the existing MQB serializer accepts the result.
    const auto bytes = mqrz::serialize(program);

    assert(!bytes.empty());
    assert(bytes.size() > 24);

    // Verify compiler diagnostics.
    auto invalid = compiler.compile(R"(
        pin LED = output(2);
        write(UNKNOWN, HIGH);
    )");

    assert(!invalid.success);
    assert(!invalid.diagnostics.empty());

    // Verify that a subsequent successful compilation works.
    auto validAgain = compiler.compile(R"(
        const bool ENABLED = true;
        halt;
    )");

    assert(validAgain.success);

    std::cout << "MQrz compiler test passed.\n";
    std::cout << "Instructions: " << program.code.size() << '\n';
    std::cout << "MQB size: " << bytes.size() << " bytes\n";

    // Verify if/else bytecode generation.
    auto conditional = compiler.compile(R"(
        pin LED = output(2);

        const bool ENABLED = true;
        const int HIGH = 1;
        const int LOW = 0;

        loop {
            if (ENABLED) {
                write(LED, HIGH);
            } else {
                write(LED, LOW);
            }

            pause;
        }
    )");

    if (!conditional.success) {
        for (const auto &diagnostic: conditional.diagnostics) {
            std::cerr
                    << diagnostic.line << ":"
                    << diagnostic.column << ": "
                    << diagnostic.message << '\n';
        }

        return 1;
    }

    const auto &conditionalCode = conditional.program.code;

    assert(conditionalCode.size() == 10);

    // Load ENABLED into register 0.
    assert(opcode(conditionalCode[0]) == mqrz::Op::LoadConst);
    assert(operandA(conditionalCode[0]) == 0);
    assert(operandB(conditionalCode[0]) == 0);

    // If ENABLED is zero, jump to the else branch.
    assert(opcode(conditionalCode[1]) == mqrz::Op::JmpIfZero);
    assert(operandA(conditionalCode[1]) == 0);
    assert(operandB(conditionalCode[1]) == 5);

    // True branch: write HIGH.
    assert(opcode(conditionalCode[2]) == mqrz::Op::LoadConst);
    assert(operandB(conditionalCode[2]) == 1);
    assert(opcode(conditionalCode[3]) == mqrz::Op::WritePin);

    // Skip the else branch.
    assert(opcode(conditionalCode[4]) == mqrz::Op::Jmp);
    assert(operandB(conditionalCode[4]) == 7);

    // False branch: write LOW.
    assert(opcode(conditionalCode[5]) == mqrz::Op::LoadConst);
    assert(operandB(conditionalCode[5]) == 2);
    assert(opcode(conditionalCode[6]) == mqrz::Op::WritePin);

    // Both branches converge at pause.
    assert(opcode(conditionalCode[7]) == mqrz::Op::Pause);

    // Loop back to the beginning.
    assert(opcode(conditionalCode[8]) == mqrz::Op::Jmp);
    assert(operandB(conditionalCode[8]) == 0);

    assert(opcode(conditionalCode[9]) == mqrz::Op::Halt);

    // Nested conditionals must compile.
    auto nested = compiler.compile(R"(
        const bool OUTER = true;
        const bool INNER = false;

        if (OUTER) {
            if (INNER) {
                halt;
            } else {
                pause;
            }
        } else {
            halt;
        }
    )");

    assert(nested.success);

    // Integer constants must not be accepted as conditions.
    auto invalidCondition = compiler.compile(R"(
        const int VALUE = 1;

        if (VALUE) {
            halt;
        }
    )");

    assert(!invalidCondition.success);
    assert(!invalidCondition.diagnostics.empty());

    // Input pin conditions must generate ReadPin.
    auto inputCondition = compiler.compile(R"(
        pin LED = output(2);
        pin BUTTON = input(4);

        const int HIGH = 1;
        const int LOW = 0;

        loop {
            if (read(BUTTON)) {
                write(LED, HIGH);
            } else {
                write(LED, LOW);
            }

            pause;
        }
    )");

    if (!inputCondition.success) {
        for (const auto &diagnostic: inputCondition.diagnostics) {
            std::cerr
                    << diagnostic.line << ":"
                    << diagnostic.column << ": "
                    << diagnostic.message << '\n';
        }

        return 1;
    }

    const auto &inputCode = inputCondition.program.code;

    assert(opcode(inputCode[0]) == mqrz::Op::ReadPin);
    assert(operandA(inputCode[0]) == 0);
    assert(operandB(inputCode[0]) == 1);

    assert(opcode(inputCode[1]) == mqrz::Op::JmpIfZero);

    // Output pins cannot be read.
    auto invalidRead = compiler.compile(R"(
        pin LED = output(2);

        if (read(LED)) {
            halt;
        }
    )");

    assert(!invalidRead.success);
    assert(!invalidRead.diagnostics.empty());

    // Unknown input pins must be rejected.
    auto unknownInput = compiler.compile(R"(
        if (read(BUTTON)) {
            halt;
        }
    )");

    assert(!unknownInput.success);
    assert(!unknownInput.diagnostics.empty());

    // Negated boolean constant.
    auto negatedConstant = compiler.compile(R"(
        const bool ENABLED = false;

        if (!ENABLED) {
            halt;
        } else {
            pause;
        }
    )");

    if (!negatedConstant.success) {
        for (const auto &diagnostic: negatedConstant.diagnostics) {
            std::cerr
                    << diagnostic.line << ":"
                    << diagnostic.column << ": "
                    << diagnostic.message << '\n';
        }

        return 1;
    }

    const auto &negatedCode = negatedConstant.program.code;

    assert(opcode(negatedCode[0]) == mqrz::Op::LoadConst);
    assert(opcode(negatedCode[1]) == mqrz::Op::JmpIfZero);
    assert(operandB(negatedCode[1]) == 3);

    assert(opcode(negatedCode[2]) == mqrz::Op::Jmp);
    assert(operandB(negatedCode[2]) == 5);

    assert(opcode(negatedCode[3]) == mqrz::Op::Halt);
    assert(opcode(negatedCode[4]) == mqrz::Op::Jmp);
    assert(operandB(negatedCode[4]) == 6);

    assert(opcode(negatedCode[5]) == mqrz::Op::Pause);

    // Negated physical input.
    auto negatedInput = compiler.compile(R"(
        pin BUTTON = input(4);

        if (!read(BUTTON)) {
            halt;
        }
    )");

    if (!negatedInput.success) {
        for (const auto &diagnostic: negatedInput.diagnostics) {
            std::cerr
                    << diagnostic.line << ":"
                    << diagnostic.column << ": "
                    << diagnostic.message << '\n';
        }

        return 1;
    }

    const auto &negatedInputCode = negatedInput.program.code;

    assert(opcode(negatedInputCode[0]) == mqrz::Op::ReadPin);
    assert(opcode(negatedInputCode[1]) == mqrz::Op::JmpIfZero);
    assert(opcode(negatedInputCode[2]) == mqrz::Op::Jmp);

    // Nested negated conditions.
    auto nestedNegation = compiler.compile(R"(
        const bool OUTER = true;
        const bool INNER = false;

        if (OUTER) {
            if (!INNER) {
                halt;
            }
        }
    )");

    assert(nestedNegation.success);

    return 0;
}
