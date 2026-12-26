#pragma once

#include "KdpClient.hpp"
#include "SerialPort.hpp"

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace mqrz::kdp {
    enum class SessionState {
        Disconnected,
        Idle,
        Uploading,
        Running,
        Stopping
    };

    class KdpSession {
    public:
        bool connect(const std::string &devicePath, speed_t baud = B115200) {
            std::lock_guard<std::mutex> lock(mutex_);
            disconnectLocked();

            if (!port_.openPort(devicePath, baud, /*nonBlocking=*/true)) {
                lastError_ = "Failed to open serial port: " + devicePath;
                return false;
            }
            state_ = SessionState::Idle;
            lastError_.clear();

            if (!port_.writeStr(makePingFrame())) {
                lastError_ = "Failed to send PING";
                disconnectLocked();
                return false;
            }
            return true;
        }

        void disconnect() {
            std::lock_guard<std::mutex> lock(mutex_);
            disconnectLocked();
        }

        SessionState state() const {
            std::lock_guard<std::mutex> lock(mutex_);
            return state_;
        }

        bool isConnected() const {
            std::lock_guard<std::mutex> lock(mutex_);
            return state_ != SessionState::Disconnected;
        }

        std::string lastError() const {
            std::lock_guard<std::mutex> lock(mutex_);
            return lastError_;
        }

        bool deployAndRun(const std::string &remoteName,
                          const std::vector<uint8_t> &mqbBytes,
                          uint32_t tickMs = 300) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_ == SessionState::Disconnected) {
                lastError_ = "Not connected";
                return false;
            }
            if (mqbBytes.size() < 24) {
                lastError_ = "Invalid MQB payload size";
                return false;
            }

            pendingRunPath_ = "/mqrz/" + remoteName;
            pendingTickMs_ = tickMs;
            state_ = SessionState::Uploading;
            lastError_.clear();

            const std::string hdr = makeUploadHeader(remoteName, mqbBytes);
            if (!port_.writeStr(hdr) || !port_.writeAll(mqbBytes.data(), mqbBytes.size())) {
                lastError_ = "Failed to write UPLOAD frame";
                state_ = SessionState::Idle;
                return false;
            }
            return true;
        }

        bool requestStop() {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_ != SessionState::Running) {
                lastError_ = "VM is not running";
                return false;
            }
            state_ = SessionState::Stopping;
            if (!port_.writeStr(makeStopFrame())) {
                lastError_ = "Failed to send STOP";
                state_ = SessionState::Idle;
                return false;
            }
            return true;
        }

        void poll() {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_ == SessionState::Disconnected) return;

            std::string line;
            while (port_.tryReadLine(line)) {
                if (line.empty()) continue;
                KdpMessage msg = parseKdpLine(line);
                handleTransitionLocked(msg);
                events_.push_back(std::move(msg));
            }
        }

        bool popEvent(KdpMessage &out) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (events_.empty()) return false;
            out = std::move(events_.front());
            events_.pop_front();
            return true;
        }

    private:
        void disconnectLocked() {
            port_.closePort();
            state_ = SessionState::Disconnected;
            events_.clear();
        }

        void handleTransitionLocked(const KdpMessage &msg) {
            if (msg.type == "ERR") {
                lastError_ = msg.msg.empty() ? "ESP32 error" : msg.msg;
                state_ = SessionState::Idle;
                return;
            }
            if (state_ == SessionState::Uploading && msg.type == "OK" && msg.cmd == "UPLOAD") {
                if (port_.writeStr(makeRunFrame(pendingRunPath_, pendingTickMs_))) {
                    state_ = SessionState::Running;
                } else {
                    lastError_ = "Failed to send RUN after UPLOAD";
                    state_ = SessionState::Idle;
                }
                return;
            }
            if (msg.type == "OK" && msg.cmd == "STOP") {
                state_ = SessionState::Idle;
                return;
            }
            if ((state_ == SessionState::Running || state_ == SessionState::Stopping) &&
                msg.type == "LOG" &&
                (msg.msg == "DONE" ||
                 msg.msg == "HALT" ||
                 msg.msg == "HALTED" ||
                 msg.msg == "STOPPED")) {
                state_ = SessionState::Idle;
            }
        }

        mutable std::mutex mutex_;
        SerialPort port_;
        SessionState state_ = SessionState::Disconnected;
        std::string pendingRunPath_;
        uint32_t pendingTickMs_ = 300;
        std::string lastError_;
        std::deque<KdpMessage> events_;
    };
} // namespace mqrz::kdp
