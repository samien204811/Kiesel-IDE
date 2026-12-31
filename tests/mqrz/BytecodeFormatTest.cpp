#include "../../src/mqrz/MqrzBytecode.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>

namespace {
    void require(bool condition, const std::string &message) {
        if (!condition) {
            std::cerr << "[FAIL] " << message << '\n';
            std::exit(1);
        }
    }

    uint16_t readU16(const std::vector<uint8_t> &data, size_t offset) {
        return static_cast<uint16_t>(data[offset]) |
               (static_cast<uint16_t>(data[offset + 1]) << 8);
    }

    uint32_t readU32(const std::vector<uint8_t> &data, size_t offset) {
        return static_cast<uint32_t>(data[offset]) |
               (static_cast<uint32_t>(data[offset + 1]) << 8) |
               (static_cast<uint32_t>(data[offset + 2]) << 16) |
               (static_cast<uint32_t>(data[offset + 3]) << 24);
    }

    void testV1HeaderAndSections() {
        using namespace mqrz;

        Program program;

        program.pins = {
            {0, 1, 2}
        };

        program.consts = {
            {1, 1234}
        };

        program.code = {
            packInst(Op::LoadConst, 0, 0),
            packInst(Op::WritePin, 0, 0),
            packInst(Op::Halt, 0, 0)
        };

        program.lines = {1, 2, 3};

        const auto bytes = serialize(program);

        const std::string outputPath = "mqrz_v2_test.mqb";

        std::ofstream output(
            outputPath,
            std::ios::binary | std::ios::trunc
        );

        require(output.is_open(),
                "Could not create MQB v2 test artifact");

        output.write(
            reinterpret_cast<const char *>(bytes.data()),
            static_cast<std::streamsize>(bytes.size())
        );

        output.close();

        require(!output.fail(),
                "Could not write MQB v2 test artifact");

        std::cout << "[INFO] Wrote " << outputPath
                << " (" << bytes.size() << " bytes)\n";

        require(bytes.size() == 24 + 4 + 8 + 12 + 12,
                "Unexpected MQB v1 payload size");

        require(bytes[0] == 'M' &&
                bytes[1] == 'Q' &&
                bytes[2] == 'B' &&
                bytes[3] == '\0',
                "Invalid MQB magic");

        require(readU16(bytes, 4) == 1,
                "Expected MQB version 1");

        require(readU16(bytes, 6) == 1,
                "Expected source-line metadata flag");

        require(readU32(bytes, 8) == 1,
                "Incorrect pin count");

        require(readU32(bytes, 12) == 1,
                "Incorrect constant count");

        require(readU32(bytes, 16) == 3,
                "Incorrect instruction count");

        const uint32_t expectedCrc = readU32(bytes, 20);

        require(expectedCrc == crc32(bytes.data() + 24, bytes.size() - 24),
                "CRC does not match serialized body");

        // Pin section starts at byte 24.
        require(readU16(bytes, 24) == 0,
                "Incorrect pin port ID");

        require(bytes[26] == 1 && bytes[27] == 2,
                "Incorrect pin declaration");

        // Constant section starts at byte 28.
        require(bytes[28] == 1,
                "Incorrect constant type");

        require(readU32(bytes, 32) == 1234,
                "Incorrect constant value");

        // Instructions start at byte 36.
        require(readU32(bytes, 36) == program.code[0],
                "First instruction mismatch");

        require(readU32(bytes, 40) == program.code[1],
                "Second instruction mismatch");

        require(readU32(bytes, 44) == program.code[2],
                "Third instruction mismatch");

        // Source-line metadata starts at byte 48.
        require(readU32(bytes, 48) == 1 &&
                readU32(bytes, 52) == 2 &&
                readU32(bytes, 56) == 3,
                "Incorrect source-line metadata");

        std::cout << "[PASS] MQB v1 header and sections\n";
    }

    void testV1WithoutSourceLines() {
        using namespace mqrz;

        Program program;
        program.code = {
            packInst(Op::Halt, 0, 0)
        };

        const auto bytes = serialize(program);

        std::cout << "[DEBUG] Strings in program: "
                << program.strings.size() << '\n';

        std::cout << "[DEBUG] Serialized version: "
                << readU16(bytes, 4) << '\n';

        std::cout << "[DEBUG] Serialized size: "
                << bytes.size() << '\n';

        require(bytes.size() == 28,
                "Unexpected payload size without source lines");

        require(readU16(bytes, 4) == 1,
                "Expected MQB version 1");

        require(readU16(bytes, 6) == 0,
                "Unexpected flags without source lines");

        require(readU32(bytes, 16) == 1,
                "Incorrect instruction count");

        require(readU32(bytes, 24) == program.code[0],
                "Instruction data mismatch");

        std::cout << "[PASS] MQB v1 without source lines\n";
    }

    void testV2StringTable() {
        using namespace mqrz;

        Program program;

        program.code = {
            packInst(Op::Halt, 0, 0)
        };

        program.lines = {1};

        program.strings = {
            "Hello, MQrz!",
            "KieselIDE",
            "Display ready"
        };

        const auto bytes = serialize(program);

        std::cout << "[DEBUG] V2 strings: "
                << program.strings.size() << '\n';

        std::cout << "[DEBUG] V2 version: "
                << readU16(bytes, 4) << '\n';

        std::cout << "[DEBUG] V2 size: "
                << bytes.size() << '\n';

        const std::string outputPath = "mqrz_v2_test.mqb";

        std::ofstream output(
            outputPath,
            std::ios::binary | std::ios::trunc
        );

        require(output.is_open(),
                "Could not create MQB v2 test artifact");

        output.write(
            reinterpret_cast<const char *>(bytes.data()),
            static_cast<std::streamsize>(bytes.size())
        );

        output.close();

        require(!output.fail(),
                "Could not write MQB v2 test artifact");

        std::cout << "[INFO] Exported " << outputPath << '\n';

        require(!bytes.empty(), "MQB v2 serialization failed");

        require(readU16(bytes, 4) == 2,
                "String programs must use MQB version 2");

        require(readU16(bytes, 6) == 3,
                "MQB v2 should set source-line and string-table flags");

        require(readU32(bytes, 16) == 1,
                "Incorrect MQB v2 instruction count");

        // Header 24 + instruction 4 + source line 4 = 32.
        size_t offset = 32;

        const std::vector<std::string> expected = {
            "Hello, MQrz!",
            "KieselIDE",
            "Display ready"
        };

        for (const auto &str: expected) {
            require(readU16(bytes, offset) == str.size(),
                    "Incorrect serialized string length");

            offset += 2;

            require(
                std::string(bytes.begin() + offset,
                            bytes.begin() + offset + str.size()) == str,
                "Serialized string content mismatch"
            );

            offset += str.size();
        }

        require(offset == bytes.size(),
                "Unexpected trailing bytes in MQB v2");

        require(readU32(bytes, 20) ==
                crc32(bytes.data() + 24, bytes.size() - 24),
                "MQB v2 CRC mismatch");

        std::cout << "[PASS] MQB v2 string table\n";
    }

    void testEmptyProgram() {
        using namespace mqrz;

        Program program;

        const auto bytes = serialize(program);

        require(bytes.size() == 24,
                "Empty program should produce a valid 24-byte header");

        require(readU16(bytes, 4) == 1,
                "Empty program should use MQB version 1");

        require(readU16(bytes, 6) == 0,
                "Empty program should have no flags");

        require(readU32(bytes, 20) == 0,
                "Empty body should have CRC zero");

        std::cout << "[PASS] Empty MQB program\n";
    }

    void testInvalidSourceLines() {
        using namespace mqrz;

        Program program;

        program.code = {
            packInst(Op::Nop, 0, 0),
            packInst(Op::Halt, 0, 0)
        };

        program.lines = {1};

        const auto bytes = serialize(program);

        require(bytes.empty(),
                "Mismatched source-line count should fail serialization");

        std::cout << "[PASS] Invalid source-line metadata rejected\n";
    }

    void testDisplayOpcodes() {
        using mqrz::Op;

        require(static_cast<uint8_t>(Op::DisplayInit) == 0x10,
                "DisplayInit opcode must be 0x10");

        require(static_cast<uint8_t>(Op::DisplayClear) == 0x11,
                "DisplayClear opcode must be 0x11");

        require(static_cast<uint8_t>(Op::DisplayText) == 0x12,
                "DisplayText opcode must be 0x12");

        require(static_cast<uint8_t>(Op::DisplayShow) == 0x13,
                "DisplayShow opcode must be 0x13");

        const uint32_t init = mqrz::packInst(Op::DisplayInit, 128, 64);
        require((init & 0xFF) == 0x10, "DisplayInit encoding incorrect");
        require(((init >> 8) & 0xFF) == 128, "DisplayInit width incorrect");
        require(((init >> 16) & 0xFFFF) == 64, "DisplayInit height incorrect");

        const uint32_t text = mqrz::packInst(Op::DisplayText, 2, 0x1008);
        require((text & 0xFF) == 0x12, "DisplayText encoding incorrect");
        require(((text >> 8) & 0xFF) == 2, "DisplayText string index incorrect");
        require(((text >> 16) & 0xFFFF) == 0x1008,
                "DisplayText coordinates incorrect");

        std::cout << "[PASS] OLED opcode values and operand encoding\n";
    }
} // namespace

int main() {
    testV1HeaderAndSections();
    testV1WithoutSourceLines();
    testV2StringTable();
    testEmptyProgram();
    testInvalidSourceLines();
    testDisplayOpcodes();


    std::cout << "\nAll MQrz bytecode format tests passed.\n";
    return 0;
}
