//
// Created by Samien Shrestha on 31/12/2026.
//

#include "mqrz/kdp/KdpClient.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace mqrz;
using namespace mqrz::kdp;

void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        std::exit(1);
    }
}

void testPingFrame() {
    require(
        makePingFrame() == "{\"cmd\":\"PING\"}\n",
        "PING frame should match the protocol format"
    );
}

void testStopFrame() {
    require(
        makeStopFrame() == "{\"cmd\":\"STOP\"}\n",
        "STOP frame should match the protocol format"
    );
}

void testJsonEscaping() {
    const std::string input =
        "Quote: \" Backslash: \\ Newline:\n Tab:\t";

    const std::string expected =
        "Quote: \\\" Backslash: \\\\ Newline:\\n Tab:\\t";

    require(
        escapeJsonString(input) == expected,
        "JSON string escaping failed"
    );
}

void testUploadHeader() {
    std::vector<uint8_t> bytes(28, 0);

    bytes[24] = 0x11;
    bytes[25] = 0x22;
    bytes[26] = 0x33;
    bytes[27] = 0x44;

    const std::string header = makeUploadHeader("test.mqb", bytes);

    require(
        header.find("\"cmd\":\"UPLOAD\"") != std::string::npos,
        "UPLOAD command missing"
    );

    require(
        header.find("\"name\":\"test.mqb\"") != std::string::npos,
        "UPLOAD filename missing"
    );

    require(
        header.find("\"size\":28") != std::string::npos,
        "UPLOAD payload size incorrect"
    );

    require(
        header.find(
            "\"crc32\":" + std::to_string(payloadCrc32(bytes))
        ) != std::string::npos,
        "UPLOAD CRC incorrect"
    );

    require(
        !header.empty() && header.back() == '\n',
        "UPLOAD header must end with newline"
    );
}

void testUploadHeaderEscaping() {
    const std::vector<uint8_t> bytes(24, 0);

    const std::string header =
        makeUploadHeader("test\"file\\name.mqb", bytes);

    require(
        header.find("test\\\"file\\\\name.mqb") != std::string::npos,
        "UPLOAD filename was not escaped correctly"
    );
}

void testPayloadCrc() {
    std::vector<uint8_t> bytes(28, 0);

    bytes[24] = 0x11;
    bytes[25] = 0x22;
    bytes[26] = 0x33;
    bytes[27] = 0x44;

    require(
        payloadCrc32(bytes) == crc32(bytes.data() + 24, 4),
        "Payload CRC should cover only the MQB body"
    );

    require(
        payloadCrc32(std::vector<uint8_t>(24, 0)) == 0,
        "Header-only payload should have CRC zero"
    );
}

void testRunFrame() {
    const std::string frame =
        makeRunFrame("/mqrz/test.mqb", 300);

    require(
        frame.find("\"cmd\":\"RUN\"") != std::string::npos,
        "RUN command missing"
    );

    require(
        frame.find("\"path\":\"/mqrz/test.mqb\"") != std::string::npos,
        "RUN path incorrect"
    );

    require(
        frame.find("\"tick_ms\":300") != std::string::npos,
        "RUN tick interval incorrect"
    );

    require(
        !frame.empty() && frame.back() == '\n',
        "RUN frame must end with newline"
    );
}

void testRunFrameEscaping() {
    const std::string frame =
        makeRunFrame("/mqrz/test\"file.mqb", 500);

    require(
        frame.find("/mqrz/test\\\"file.mqb") != std::string::npos,
        "RUN path was not escaped correctly"
    );
}

void testParsePong() {
    const auto message =
        parseKdpLine(R"({"type":"PONG"})");

    require(message.type == "PONG", "PONG type incorrect");
    require(message.raw == R"({"type":"PONG"})", "Raw response not preserved");
}

void testParseUploadResponse() {
    const auto message =
        parseKdpLine(R"({"type":"OK","cmd":"UPLOAD"})");

    require(message.type == "OK", "Response type incorrect");
    require(message.cmd == "UPLOAD", "Response command incorrect");
}

void testParseRuntimeError() {
    const auto message =
        parseKdpLine(
            R"({"type":"ERR","msg":"Invalid opcode","pc":12,"line":7})"
        );

    require(message.type == "ERR", "Error type incorrect");
    require(message.msg == "Invalid opcode", "Error message incorrect");
    require(message.pc == 12, "Error program counter incorrect");
    require(message.line == 7, "Error source line incorrect");
}

void testParseLogResponse() {
    const auto message =
        parseKdpLine(
            R"({"type":"LOG","msg":"STOPPED","pc":5,"line":3})"
        );

    require(message.type == "LOG", "LOG type incorrect");
    require(message.msg == "STOPPED", "LOG message incorrect");
    require(message.pc == 5, "LOG program counter incorrect");
    require(message.line == 3, "LOG source line incorrect");
}

void testParseMissingFields() {
    const auto message =
        parseKdpLine(R"({"type":"PONG"})");

    require(message.cmd.empty(), "Missing command should default to empty");
    require(message.msg.empty(), "Missing message should default to empty");
    require(message.path.empty(), "Missing path should default to empty");
    require(message.pc == -1, "Missing PC should default to -1");
    require(message.line == 0, "Missing line should default to zero");
}

void testParseNegativeProgramCounter() {
    const auto message =
        parseKdpLine(R"({"type":"ERR","pc":-1,"line":0})");

    require(message.pc == -1, "Negative PC parsing failed");
    require(message.line == 0, "Zero line parsing failed");
}

} // namespace

int main() {
    testPingFrame();
    testStopFrame();
    testJsonEscaping();
    testUploadHeader();
    testUploadHeaderEscaping();
    testPayloadCrc();
    testRunFrame();
    testRunFrameEscaping();

    testParsePong();
    testParseUploadResponse();
    testParseRuntimeError();
    testParseLogResponse();
    testParseMissingFields();
    testParseNegativeProgramCounter();

    std::cout << "All MQrz KDP protocol tests passed.\n";
    return 0;
}