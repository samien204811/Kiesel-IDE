#pragma once

#include "KdpSession.hpp"
#include "SerialPort.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace mqrz::kdp {
    struct ConsoleEntry {
        std::string type;
        std::string cmd;
        std::string text;
        int pc = -1;
        int line = 0;
        bool isError = false;
    };

    class KdpUiController {
    public:
        void refreshPorts() {
            const std::string previous =
                    selectedPortIdx_ >= 0 &&
                    selectedPortIdx_ < static_cast<int>(ports_.size())
                        ? ports_[static_cast<size_t>(selectedPortIdx_)]
                        : std::string{};

            ports_ = SerialPort::listPorts();

            selectedPortIdx_ = -1;

            for (size_t i = 0; i < ports_.size(); ++i) {
                if (ports_[i] == previous) {
                    selectedPortIdx_ = static_cast<int>(i);
                    break;
                }
            }

            if (selectedPortIdx_ < 0 && !ports_.empty()) {
                selectedPortIdx_ = 0;
            }
        }

        const std::vector<std::string> &ports() const { return ports_; }
        int &selectedPortIndex() { return selectedPortIdx_; }

        bool connectSelected() {
            if (selectedPortIdx_ < 0 ||
                selectedPortIdx_ >= static_cast<int>(ports_.size())) {
                uiError_ = "No serial port selected";
                return false;
            }

            const std::string device =
                    ports_[static_cast<size_t>(selectedPortIdx_)];

            uiError_.clear();

            ConsoleEntry attempt;
            attempt.type = "INFO";
            attempt.text = "Connecting to " + device;
            console_.push_back(std::move(attempt));

            const bool ok = session_.connect(device);

            ConsoleEntry result;
            result.type = ok ? "INFO" : "ERR";
            result.isError = !ok;
            result.text = ok
                              ? "Serial connection opened. Waiting for PONG..."
                              : session_.lastError();

            console_.push_back(std::move(result));

            if (!ok) {
                uiError_ = session_.lastError();
            }

            return ok;
        }

        void disconnect() {
            uiError_.clear();
            session_.disconnect();
        }

        bool deployAndRun(const std::string &remoteName,
                          const std::vector<uint8_t> &mqbBytes,
                          uint32_t tickMs = 300) {
            uiError_.clear();
            const bool ok = session_.deployAndRun(remoteName, mqbBytes, tickMs);
            if (!ok) {
                uiError_ = session_.lastError();
            }
            return ok;
        }

        bool requestStop() {
            uiError_.clear();
            const bool ok = session_.requestStop();
            if (!ok) {
                uiError_ = session_.lastError();
            }
            return ok;
        }

        void tick(size_t maxEventsPerFrame = 64) {
            session_.poll();

            KdpMessage msg;
            size_t drained = 0;
            while (drained < maxEventsPerFrame && session_.popEvent(msg)) {
                ++drained;
                ConsoleEntry entry;
                entry.type = msg.type;
                entry.cmd = msg.cmd;
                entry.pc = msg.pc;
                entry.line = msg.line;
                entry.isError = (msg.type == "ERR");

                if (msg.type == "ERR") {
                    entry.text = msg.msg.empty() ? "Device error" : msg.msg;
                    uiError_ = entry.text;
                } else if (msg.type == "LOG") {
                    entry.text = msg.msg;
                } else if (msg.type == "OK") {
                    entry.text = "OK " + msg.cmd + (msg.path.empty() ? "" : (" (" + msg.path + ")"));
                } else if (msg.type == "PONG") {
                    entry.text = "PONG";
                } else {
                    entry.text = msg.raw;
                }

                console_.push_back(std::move(entry));
            }
        }

        SessionState state() const { return session_.state(); }
        bool isConnected() const { return session_.isConnected(); }

        std::string activeError() const {
            if (!uiError_.empty()) return uiError_;
            return session_.lastError();
        }

        const std::vector<ConsoleEntry> &console() const { return console_; }
        void clearConsole() { console_.clear(); }

    private:
        KdpSession session_;
        std::vector<std::string> ports_;
        int selectedPortIdx_ = -1;
        std::string uiError_;
        std::vector<ConsoleEntry> console_;
    };
} // namespace mqrz::kdp
