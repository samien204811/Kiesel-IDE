#include "../../src/mqrz/MqrzBytecode.hpp"
#include "../../src/mqrz/kdp/KdpClient.hpp"
#include "../../src/mqrz/kdp/SerialPort.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {
    constexpr uint16_t kPortLed = 0;
    constexpr uint8_t kPinDirOutput = 1;
    constexpr uint8_t kGpioLed = 2;
    constexpr uint8_t kConstTagInt = 1;
    constexpr uint8_t kRegZero = 0;
    constexpr uint32_t kDefaultSourceLine = 1;
    constexpr uint32_t kDefaultTickMs = 300;
    constexpr const char *kOutputPath = "tests/mqrz/test.mqb";
    constexpr const char *kRemotePath = "/mqrz/test.mqb";

    mqrz::Program buildBlinkProgram(bool loopForever = true) {
        using mqrz::Op;
        using mqrz::packInst;

        mqrz::Program prog;
        prog.pins = {
            {kPortLed, kPinDirOutput, kGpioLed},
        };
        prog.consts = {
            {kConstTagInt, 0},
            {kConstTagInt, 1},
        };
        prog.code = {
            packInst(Op::LoadConst, kRegZero, 1),
            packInst(Op::WritePin, kPortLed, kRegZero),
            packInst(Op::Pause, 0, 0),
            packInst(Op::LoadConst, kRegZero, 0),
            packInst(Op::WritePin, kPortLed, kRegZero),
            packInst(Op::Pause, 0, 0),
            loopForever ? packInst(Op::Jmp, 0, 0) : packInst(Op::Halt, 0, 0),
        };
        prog.lines.assign(prog.code.size(), kDefaultSourceLine);
        return prog;
    }

    std::string resolveSerialDevice(int argc, char **argv) {
        if (argc > 1 && argv[1] && argv[1][0] != '\0') {
            return argv[1];
        }
        const char *envDev = std::getenv("MQRZ_SERIAL_PORT");
        if (envDev && envDev[0] != '\0') {
            return envDev;
        }
        return {};
    }

    bool sendPing(mqrz::kdp::SerialPort &port, std::string &line) {
        if (!port.writeStr(mqrz::kdp::makePingFrame()) || !port.readLine(line, 40)) {
            std::cerr << "PING failed (is Thonny or another serial monitor holding the port?)\n";
            return false;
        }
        std::cout << "ESP32: " << line << '\n' << std::flush;
        return mqrz::kdp::parseKdpLine(line).type == "PONG";
    }

    bool uploadProgram(mqrz::kdp::SerialPort &port,
                       const std::string &remoteName,
                       const std::vector<uint8_t> &bytes,
                       std::string &line) {
        const std::string uploadHdr = mqrz::kdp::makeUploadHeader(remoteName, bytes);
        if (!port.writeStr(uploadHdr) || !port.writeAll(bytes.data(), bytes.size())) {
            std::cerr << "UPLOAD write failed\n";
            return false;
        }

        if (!port.readLine(line, 40)) {
            std::cerr << "UPLOAD response timeout\n";
            return false;
        }
        std::cout << "ESP32: " << line << '\n' << std::flush;

        const auto rsp = mqrz::kdp::parseKdpLine(line);
        if (rsp.type == "ERR") {
            std::cerr << "UPLOAD rejected: " << rsp.msg
                      << " (pc=" << rsp.pc << ", line=" << rsp.line << ")\n";
            return false;
        }
        return rsp.type == "OK" && rsp.cmd == "UPLOAD";
    }

    bool runAndStopProgram(mqrz::kdp::SerialPort &port,
                           const std::string &remotePath,
                           uint32_t tickMs,
                           bool loopForever) {
        std::cout << "Sending RUN...\n" << std::flush;
        if (!port.writeStr(mqrz::kdp::makeRunFrame(remotePath, tickMs))) {
            std::cerr << "RUN write failed\n";
            return false;
        }

        std::string line;
        int runLines = 0;
        bool sawErr = false;
        bool finishedEarly = false;

        const int maxSlices = loopForever ? 8 : 40;
        for (int i = 0; i < maxSlices; ++i) {
            if (port.readLine(line, 1) && !line.empty()) {
                std::cout << "ESP32: " << line << '\n' << std::flush;
                ++runLines;

                const auto rsp = mqrz::kdp::parseKdpLine(line);
                if (rsp.type == "ERR") {
                    std::cerr << "Runtime error: " << rsp.msg
                              << " (pc=" << rsp.pc << ", line=" << rsp.line << ")\n";
                    sawErr = true;
                    break;
                }
                if (!loopForever && rsp.type == "LOG" &&
                    (rsp.msg == "DONE" || rsp.msg == "HALT" || rsp.msg == "STOPPED")) {
                    finishedEarly = true;
                    break;
                }
            }
        }
        if (sawErr) {
            return false;
        }
        if (runLines == 0) {
            std::cout << "ESP32: <no RUN output before STOP>\n" << std::flush;
        }
        if (finishedEarly) {
            return true;
        }

        std::cout << "Sending STOP...\n" << std::flush;
        if (!port.writeStr(mqrz::kdp::makeStopFrame())) {
            std::cerr << "STOP write failed\n";
            return false;
        }

        bool gotStopOk = false;
        for (int i = 0; i < 30; ++i) {
            if (port.readLine(line, 2) && !line.empty()) {
                std::cout << "ESP32: " << line << '\n' << std::flush;

                const auto rsp = mqrz::kdp::parseKdpLine(line);
                if (rsp.type == "ERR") {
                    std::cerr << "STOP error: " << rsp.msg
                              << " (pc=" << rsp.pc << ", line=" << rsp.line << ")\n";
                    return false;
                }
                if (rsp.type == "OK" && rsp.cmd == "STOP") {
                    gotStopOk = true;
                    break;
                }
            }
        }
        if (!gotStopOk) {
            std::cout << "ESP32: <no STOP OK>\n" << std::flush;
        }

        return gotStopOk;
    }
} // namespace

int main(int argc, char **argv) {
    const bool loopForever = true;
    const mqrz::Program prog = buildBlinkProgram(loopForever);

    if (!mqrz::writeFile(kOutputPath, prog)) {
        std::cerr << "Failed to write " << kOutputPath << '\n';
        return 1;
    }

    const std::vector<uint8_t> bytes = mqrz::serialize(prog);
    if (bytes.empty()) {
        std::cerr << "Failed to serialize program\n";
        return 1;
    }

    std::cout << "MQrz bytecode generated successfully.\n"
              << "Instructions: " << prog.code.size() << '\n'
              << "Pins: " << prog.pins.size() << '\n'
              << "Constants: " << prog.consts.size() << '\n'
              << "Bytes: " << bytes.size() << '\n'
              << std::flush;

    const std::string serialDevice = resolveSerialDevice(argc, argv);
    if (serialDevice.empty()) {
        std::cerr << "No serial device configured. "
                  << "Pass the device as an argument or set MQRZ_SERIAL_PORT.\\n";
        return 2;
    }

    mqrz::kdp::SerialPort port;
    if (!port.openPort(serialDevice)) {
        std::cerr << "Failed to open serial port: " << serialDevice << '\n';
        return 1;
    }

    std::string line;
    if (!sendPing(port, line)) {
        return 1;
    }

    if (!uploadProgram(port, "test.mqb", bytes, line)) {
        return 1;
    }

    if (!runAndStopProgram(port, kRemotePath, kDefaultTickMs, loopForever)) {
        return 1;
    }

    return 0;
}