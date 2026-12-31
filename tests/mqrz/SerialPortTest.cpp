//
// Created by Samien Shrestha on 31/12/2026.
//


#include "mqrz/kdp/SerialPort.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

namespace {

using mqrz::kdp::SerialPort;

void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        std::exit(1);
    }
}

class PseudoTerminal {
public:
    PseudoTerminal() {
        masterFd_ = ::posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
        require(masterFd_ >= 0, "Could not create pseudo-terminal master");

        require(::grantpt(masterFd_) == 0,
                "Could not grant pseudo-terminal permissions");

        require(::unlockpt(masterFd_) == 0,
                "Could not unlock pseudo-terminal");

        char* name = ::ptsname(masterFd_);
        require(name != nullptr, "Could not obtain pseudo-terminal path");

        slavePath_ = name;
    }

    ~PseudoTerminal() {
        if (masterFd_ >= 0) {
            ::close(masterFd_);
        }
    }

    int masterFd() const {
        return masterFd_;
    }

    const std::string& slavePath() const {
        return slavePath_;
    }

    void writeToSlave(const std::string& data) const {
        const ssize_t written =
            ::write(masterFd_, data.data(), data.size());

        require(written == static_cast<ssize_t>(data.size()),
                "Could not write complete pseudo-terminal input");
    }

    std::string readFromSlave() const {
        char buffer[1024];
        const ssize_t count =
            ::read(masterFd_, buffer, sizeof(buffer));

        if (count <= 0) {
            return {};
        }

        return std::string(buffer, static_cast<size_t>(count));
    }

private:
    int masterFd_ = -1;
    std::string slavePath_;
};

void testOpenInvalidPort() {
    SerialPort port;

    require(!port.openPort("/dev/mqrz_nonexistent_port"),
            "Opening a nonexistent port should fail");

    require(!port.isOpen(),
            "Port should remain closed after failed open");
}

void testOpenAndClose() {
    PseudoTerminal terminal;
    SerialPort port;

    require(port.openPort(terminal.slavePath(), B115200, true),
            "Could not open pseudo-terminal slave");

    require(port.isOpen(),
            "Port should report open after successful open");

    port.closePort();

    require(!port.isOpen(),
            "Port should report closed after closePort");
}

void testWriteString() {
    PseudoTerminal terminal;
    SerialPort port;

    require(port.openPort(terminal.slavePath(), B115200, true),
            "Could not open port for write test");

    const std::string message = "{\"cmd\":\"PING\"}\n";

    require(port.writeStr(message),
            "writeStr should succeed");

    require(terminal.readFromSlave() == message,
            "Written data should arrive unchanged");
}

void testWriteBinaryData() {
    PseudoTerminal terminal;
    SerialPort port;

    require(port.openPort(terminal.slavePath(), B115200, true),
            "Could not open port for binary write test");

    const uint8_t bytes[] = {
        0x00, 0x01, 0x03, 0x7F, 0x80, 0xFF
    };

    require(port.writeAll(bytes, sizeof(bytes)),
            "writeAll should succeed");

    const std::string received = terminal.readFromSlave();

    require(received.size() == sizeof(bytes),
            "Binary write size mismatch");

    for (size_t i = 0; i < sizeof(bytes); ++i) {
        require(static_cast<uint8_t>(received[i]) == bytes[i],
                "Binary write content mismatch");
    }
}

void testTryReadLine() {
    PseudoTerminal terminal;
    SerialPort port;

    require(port.openPort(terminal.slavePath(), B115200, true),
            "Could not open port for read test");

    std::string line;

    require(!port.tryReadLine(line),
            "Reading without input should return false");

    terminal.writeToSlave("{\"type\":\"PONG\"}\n");

    require(port.tryReadLine(line),
            "tryReadLine should receive a complete line");

    require(line == "{\"type\":\"PONG\"}",
            "Received line content mismatch");
}

void testReadLineCarriageReturn() {
    PseudoTerminal terminal;
    SerialPort port;

    require(port.openPort(terminal.slavePath(), B115200, true),
            "Could not open port for CRLF test");

    terminal.writeToSlave("PONG\r\n");

    std::string line;

    require(port.readLine(line, 10),
            "readLine should receive a CRLF line");

    require(line == "PONG",
            "readLine should remove trailing carriage return");
}

void testMultipleBufferedLines() {
    PseudoTerminal terminal;
    SerialPort port;

    require(port.openPort(terminal.slavePath(), B115200, true),
            "Could not open port for buffered-line test");

    terminal.writeToSlave("PONG\nOK\nSTOPPED\n");

    std::string line;

    require(port.tryReadLine(line) && line == "PONG",
            "First buffered line incorrect");

    require(port.tryReadLine(line) && line == "OK",
            "Second buffered line incorrect");

    require(port.tryReadLine(line) && line == "STOPPED",
            "Third buffered line incorrect");

    require(!port.tryReadLine(line),
            "No additional lines should remain");
}

void testPartialLineBuffering() {
    PseudoTerminal terminal;
    SerialPort port;

    require(port.openPort(terminal.slavePath(), B115200, true),
            "Could not open port for partial-line test");

    std::string line;

    terminal.writeToSlave("{\"type\":\"PO");

    require(!port.tryReadLine(line),
            "Incomplete line should not be returned");

    terminal.writeToSlave("NG\"}\n");

    require(port.tryReadLine(line),
            "Completed buffered line should be returned");

    require(line == "{\"type\":\"PONG\"}",
            "Partial-line buffering produced incorrect content");
}

void testCloseClearsBufferedData() {
    PseudoTerminal terminal;
    SerialPort port;

    require(port.openPort(terminal.slavePath(), B115200, true),
            "Could not open port for close-buffer test");

    terminal.writeToSlave("PARTIAL");

    std::string line;
    require(!port.tryReadLine(line),
            "Partial input should remain buffered");

    port.closePort();

    require(!port.isOpen(),
            "Port should be closed");

    require(!port.tryReadLine(line),
            "Closed port should not return stale buffered data");
}

} // namespace

int main() {
    testOpenInvalidPort();
    testOpenAndClose();
    testWriteString();
    testWriteBinaryData();
    testTryReadLine();
    testReadLineCarriageReturn();
    testMultipleBufferedLines();
    testPartialLineBuffering();
    testCloseClearsBufferedData();

    std::cout << "All MQrz serial port tests passed.\n";
    return 0;
}
