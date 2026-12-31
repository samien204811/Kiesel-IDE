//
// Created by Samien Shrestha on 31/12/2026.
//
#include "mqrz/MqrzBytecode.hpp"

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

    void testMaximumStringLength() {
        mqrz::Program program;
        program.code = {
            mqrz::packInst(mqrz::Op::Halt, 0, 0)
        };

        program.strings = {
            std::string(mqrz::kMaxStringBytes, 'A')
        };

        const auto bytes = mqrz::serialize(program);

        require(!bytes.empty(),
                "Maximum permitted string length should serialize");
    }

    void testStringLengthOverflow() {
        mqrz::Program program;
        program.code = {
            mqrz::packInst(mqrz::Op::Halt, 0, 0)
        };

        program.strings = {
            std::string(mqrz::kMaxStringBytes + 1, 'A')
        };

        const auto bytes = mqrz::serialize(program);

        require(bytes.empty(),
                "String exceeding maximum byte length should fail");
    }

    void testMaximumStringCount() {
        mqrz::Program program;
        program.code = {
            mqrz::packInst(mqrz::Op::Halt, 0, 0)
        };

        program.strings.assign(mqrz::kMaxStringCount, "MQrz");

        const auto bytes = mqrz::serialize(program);

        require(!bytes.empty(),
                "Maximum permitted string count should serialize");
    }

    void testStringCountOverflow() {
        mqrz::Program program;
        program.code = {
            mqrz::packInst(mqrz::Op::Halt, 0, 0)
        };

        program.strings.assign(mqrz::kMaxStringCount + 1, "MQrz");

        const auto bytes = mqrz::serialize(program);

        require(bytes.empty(),
                "Excessive string count should fail serialization");
    }

} // namespace

int main() {
    testMaximumStringLength();
    testStringLengthOverflow();
    testMaximumStringCount();
    testStringCountOverflow();

    std::cout << "All MQrz bytecode boundary tests passed.\n";
    return 0;
}