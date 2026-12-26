#include "../../src/mqrz/MqrzBytecode.hpp"
#include "../../src/mqrz/kdp/KdpSession.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {
    constexpr uint16_t kPortLed = 0;
    constexpr uint8_t kPinDirOutput = 1;
    constexpr uint8_t kGpioLed = 2;
    constexpr uint8_t kConstTagInt = 1;
    constexpr uint8_t kRegZero = 0;
    constexpr uint32_t kDefaultTickMs = 300;
    constexpr const char *kDefaultSerialDevice = "/dev/cu.usbserial-0001";

    mqrz::Program buildBlinkProgram() {
        using mqrz::Op;
        using mqrz::packInst;

        mqrz::Program prog;
        prog.pins = {{kPortLed, kPinDirOutput, kGpioLed}};
        prog.consts = {{kConstTagInt, 0}, {kConstTagInt, 1}};
        prog.code = {
            packInst(Op::LoadConst, kRegZero, 1),
            packInst(Op::WritePin, kPortLed, kRegZero),
            packInst(Op::Pause, 0, 0),
            packInst(Op::LoadConst, kRegZero, 0),
            packInst(Op::WritePin, kPortLed, kRegZero),
            packInst(Op::Pause, 0, 0),
            packInst(Op::Jmp, 0, 0),
        };
        prog.lines.assign(prog.code.size(), 1);
        return prog;
    }

    std::string resolveSerialDevice(int argc, char **argv) {
        if (argc > 1 && argv[1] && argv[1][0] != '\0') return argv[1];
        const char *envDev = std::getenv("MQRZ_SERIAL_PORT");
        if (envDev && envDev[0] != '\0') return envDev;
        return kDefaultSerialDevice;
    }

    const char *stateName(mqrz::kdp::SessionState s) {
        using mqrz::kdp::SessionState;
        switch (s) {
            case SessionState::Disconnected: return "Disconnected";
            case SessionState::Idle: return "Idle";
            case SessionState::Uploading: return "Uploading";
            case SessionState::Running: return "Running";
            case SessionState::Stopping: return "Stopping";
        }
        return "Unknown";
    }
} // namespace

int main(int argc, char **argv) {
    const std::vector<uint8_t> bytes = mqrz::serialize(buildBlinkProgram());
    if (bytes.empty()) {
        std::cerr << "Failed to serialize program\n";
        return 1;
    }

    const std::string device = resolveSerialDevice(argc, argv);
    mqrz::kdp::KdpSession session;
    if (!session.connect(device)) {
        std::cerr << "Failed to connect to " << device << '\n';
        return 1;
    }

    auto lastState = session.state();
    std::cout << "[state] " << stateName(lastState) << '\n';

    bool deployed = false;
    bool stopSent = false;
    auto runStart = std::chrono::steady_clock::now();

    // Simulate ~60 Hz UI loop (max ~6 seconds)
    for (int frame = 0; frame < 375; ++frame) {
        session.poll();

        mqrz::kdp::KdpMessage msg;
        while (session.popEvent(msg)) {
            std::cout << "[event] type=" << msg.type
                    << " cmd=" << msg.cmd
                    << " msg=" << msg.msg
                    << " pc=" << msg.pc
                    << " line=" << msg.line << '\n';

            if (msg.type == "ERR") {
                std::cerr << "Device error: " << msg.msg << '\n';
                return 1;
            }
            if (!deployed && msg.type == "PONG") {
                deployed = session.deployAndRun("test.mqb", bytes, kDefaultTickMs);
                if (!deployed) {
                    std::cerr << "deployAndRun() failed\n";
                    return 1;
                }
            }
        }

        const auto curState = session.state();
        if (curState != lastState) {
            std::cout << "[state] " << stateName(lastState) << " -> " << stateName(curState) << '\n';
            lastState = curState;
            if (curState == mqrz::kdp::SessionState::Running) {
                runStart = std::chrono::steady_clock::now();
            }
        }

        if (curState == mqrz::kdp::SessionState::Running && !stopSent) {
            const auto elapsed = std::chrono::steady_clock::now() - runStart;
            if (elapsed >= std::chrono::milliseconds(1500)) {
                std::cout << "[action] requestStop()\n";
                stopSent = session.requestStop();
            }
        }

        if (deployed && stopSent && curState == mqrz::kdp::SessionState::Idle) {
            std::cout << "Smoke test passed.\n";
            return 0;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    std::cerr << "Timed out waiting for Idle state (stuck in " << stateName(session.state()) << ")\n";
    return 1;
}
