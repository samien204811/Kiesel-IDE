//
// Created by Samien Shrestha on 31/12/2026.
//


#include "../../src/mqrz/kdp/KdpSession.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

namespace {

    void require(bool condition, const std::string &message) {
        if (!condition) {
            std::cerr << "FAILED: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    class PseudoTerminal {
    public:
        PseudoTerminal() {
            masterFd_ = ::posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);

            require(masterFd_ >= 0, "Create pseudo-terminal");

            require(::grantpt(masterFd_) == 0,
                    "Grant pseudo-terminal access");

            require(::unlockpt(masterFd_) == 0,
                    "Unlock pseudo-terminal");

            char *name = ::ptsname(masterFd_);

            require(name != nullptr,
                    "Get pseudo-terminal slave path");

            slavePath_ = name;
        }

        ~PseudoTerminal() {
            if (masterFd_ >= 0) {
                ::close(masterFd_);
            }
        }

        PseudoTerminal(const PseudoTerminal &) = delete;
        PseudoTerminal &operator=(const PseudoTerminal &) = delete;

        const std::string &slavePath() const {
            return slavePath_;
        }

        bool writeToDevice(const std::string &data) const {
            size_t sent = 0;

            while (sent < data.size()) {
                const ssize_t n = ::write(
                    masterFd_,
                    data.data() + sent,
                    data.size() - sent
                );

                if (n > 0) {
                    sent += static_cast<size_t>(n);
                    continue;
                }

                if (n < 0 && errno == EINTR) {
                    continue;
                }

                return false;
            }

            return true;
        }

        bool readFromHost(std::string &out, size_t expectedBytes) const {
            out.clear();

            for (int attempt = 0; attempt < 1000; ++attempt) {
                char buffer[512];

                const ssize_t n = ::read(
                    masterFd_,
                    buffer,
                    sizeof(buffer)
                );

                if (n > 0) {
                    out.append(buffer, static_cast<size_t>(n));

                    if (out.size() >= expectedBytes) {
                        return true;
                    }
                } else if (n < 0 && errno != EAGAIN && errno != EINTR) {
                    return false;
                }

                ::usleep(1000);
            }

            return false;
        }

    private:
        int masterFd_ = -1;
        std::string slavePath_;
    };

    std::vector<uint8_t> makeTestPayload() {
        // KdpSession only checks that the MQB header is at least 24 bytes.
        return std::vector<uint8_t>(24, 0x42);
    }

    void testDisconnectedOperations() {
        mqrz::kdp::KdpSession session;

        require(
            session.state() == mqrz::kdp::SessionState::Disconnected,
            "Initial state is Disconnected"
        );

        require(!session.isConnected(),
                "Initially not connected");

        require(
            !session.deployAndRun("test.mqb", makeTestPayload()),
            "Cannot deploy while disconnected"
        );

        require(
            session.lastError() == "Not connected",
            "Disconnected deployment reports error"
        );

        require(
            !session.requestStop(),
            "Cannot stop while disconnected"
        );
    }

    void testCompleteSessionLifecycle() {
        PseudoTerminal device;
        mqrz::kdp::KdpSession session;

        require(
            session.connect(device.slavePath()),
            "Connect to pseudo-terminal"
        );

        require(
            session.state() == mqrz::kdp::SessionState::Idle,
            "Connected state is Idle"
        );

        require(session.isConnected(),
                "Session reports connected");

        // Verify PING.
        std::string received;

        const std::string ping = "{\"cmd\":\"PING\"}\n";

        require(
            device.readFromHost(received, ping.size()),
            "Read PING from host"
        );

        require(received == ping,
                "PING frame is correct");

        // Device responds with PONG.
        require(
            device.writeToDevice("{\"type\":\"PONG\"}\n"),
            "Write PONG response"
        );

        session.poll();

        require(
            session.state() == mqrz::kdp::SessionState::Idle,
            "PONG keeps session Idle"
        );

        mqrz::kdp::KdpMessage event;

        require(session.popEvent(event),
                "PONG event is queued");

        require(event.type == "PONG",
                "PONG event type is correct");

        require(!session.popEvent(event),
                "PONG event queue is empty");

        // Start deployment.
        const std::vector<uint8_t> payload = makeTestPayload();

        require(
            session.deployAndRun("test.mqb", payload, 300),
            "Start deployment"
        );

        require(
            session.state() == mqrz::kdp::SessionState::Uploading,
            "Deployment enters Uploading state"
        );

        // Verify upload header and binary payload.
        const std::string expectedHeader =
            mqrz::kdp::makeUploadHeader("test.mqb", payload);

        require(
            device.readFromHost(
                received,
                expectedHeader.size() + payload.size()
            ),
            "Read complete upload frame"
        );

        require(
            received.substr(0, expectedHeader.size()) == expectedHeader,
            "Upload header is correct"
        );

        require(
            received.size() == expectedHeader.size() + payload.size(),
            "Upload payload size is correct"
        );

        for (size_t i = 0; i < payload.size(); ++i) {
            require(
                static_cast<uint8_t>(
                    received[expectedHeader.size() + i]
                ) == payload[i],
                "Upload payload bytes are correct"
            );
        }

        // Acknowledge upload.
        require(
            device.writeToDevice(
                "{\"type\":\"OK\",\"cmd\":\"UPLOAD\"}\n"
            ),
            "Write upload acknowledgement"
        );

        session.poll();

        require(
            session.state() == mqrz::kdp::SessionState::Running,
            "Upload acknowledgement starts RUN"
        );

        const std::string expectedRun =
            mqrz::kdp::makeRunFrame("/mqrz/test.mqb", 300);

        require(
            device.readFromHost(received, expectedRun.size()),
            "Read RUN frame"
        );

        require(received == expectedRun,
                "RUN frame contains expected path and tick");

        // Request STOP.
        require(session.requestStop(),
                "Request STOP");

        require(
            session.state() == mqrz::kdp::SessionState::Stopping,
            "STOP enters Stopping state"
        );

        const std::string stop = mqrz::kdp::makeStopFrame();

        require(
            device.readFromHost(received, stop.size()),
            "Read STOP frame"
        );

        require(received == stop,
                "STOP frame is correct");

        // Device confirms termination.
        require(
            device.writeToDevice(
                "{\"type\":\"LOG\",\"msg\":\"STOPPED\"}\n"
            ),
            "Write STOPPED event"
        );

        session.poll();

        require(
            session.state() == mqrz::kdp::SessionState::Idle,
            "STOPPED returns session to Idle"
        );

        require(session.popEvent(event),
                "Upload acknowledgement event is queued");

        require(
            event.type == "OK" && event.cmd == "UPLOAD",
            "Upload event contents are correct"
        );

        require(session.popEvent(event),
                "STOPPED event is queued");

        require(
            event.type == "LOG" && event.msg == "STOPPED",
            "STOPPED event contents are correct"
        );

        require(!session.popEvent(event),
                "Event queue is empty after draining");

        // Disconnect.
        session.disconnect();

        require(
            session.state() == mqrz::kdp::SessionState::Disconnected,
            "Disconnect returns to Disconnected"
        );

        require(!session.isConnected(),
                "Session reports disconnected");
    }

    void testRuntimeError() {
        PseudoTerminal device;
        mqrz::kdp::KdpSession session;

        require(session.connect(device.slavePath()),
                "Connect for runtime error test");

        std::string received;
        const std::string ping = mqrz::kdp::makePingFrame();

        require(device.readFromHost(received, ping.size()),
                "Read initial PING");

        require(
            session.deployAndRun("error.mqb", makeTestPayload()),
            "Start deployment for error test"
        );

        const std::string header =
            mqrz::kdp::makeUploadHeader("error.mqb", makeTestPayload());

        require(
            device.readFromHost(received, header.size() + 24),
            "Read upload frame"
        );

        require(
            device.writeToDevice(
                "{\"type\":\"ERR\",\"msg\":\"Runtime failure\"}\n"
            ),
            "Write runtime error"
        );

        session.poll();

        require(
            session.state() == mqrz::kdp::SessionState::Idle,
            "Runtime error returns session to Idle"
        );

        require(
            session.lastError() == "Runtime failure",
            "Runtime error message is retained"
        );

        mqrz::kdp::KdpMessage event;

        require(session.popEvent(event),
                "Runtime error event is queued");

        require(
            event.type == "ERR" && event.msg == "Runtime failure",
            "Runtime error event contents are correct"
        );
    }

    void testInvalidPayload() {
        PseudoTerminal device;
        mqrz::kdp::KdpSession session;

        require(session.connect(device.slavePath()),
                "Connect for invalid payload test");

        std::string received;
        const std::string ping = mqrz::kdp::makePingFrame();

        require(device.readFromHost(received, ping.size()),
                "Read initial PING");

        const std::vector<uint8_t> invalidPayload(23, 0);

        require(
            !session.deployAndRun("invalid.mqb", invalidPayload),
            "Reject payload smaller than 24 bytes"
        );

        require(
            session.state() == mqrz::kdp::SessionState::Idle,
            "Invalid payload does not change session state"
        );

        require(
            session.lastError() == "Invalid MQB payload size",
            "Invalid payload reports expected error"
        );
    }

} // namespace

int main() {
    testDisconnectedOperations();
    testCompleteSessionLifecycle();
    testRuntimeError();
    testInvalidPayload();

    std::cout << "All KDP session tests passed.\n";
    return EXIT_SUCCESS;
}
