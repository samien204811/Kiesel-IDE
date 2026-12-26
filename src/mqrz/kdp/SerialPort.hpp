#pragma once

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <termios.h>
#include <unistd.h>
#include <vector>

namespace mqrz::kdp {
    class SerialPort {
    public:
        SerialPort() = default;

        ~SerialPort() { closePort(); }

        SerialPort(const SerialPort &) = delete;

        SerialPort &operator=(const SerialPort &) = delete;

        static std::vector<std::string> listPorts() {
            std::vector<std::string> ports;
            DIR *dir = ::opendir("/dev");
            if (!dir) return ports;

            while (dirent *ent = ::readdir(dir)) {
                const std::string name = ent->d_name;
                if (name.rfind("cu.usbserial-", 0) == 0 ||
                    name.rfind("cu.usbmodem-", 0) == 0 ||
                    name.rfind("cu.SLAB_USBtoUART", 0) == 0 ||
                    name.rfind("cu.wchusbserial", 0) == 0) {
                    ports.push_back("/dev/" + name);
                }
            }
            ::closedir(dir);
            std::sort(ports.begin(), ports.end());
            return ports;
        }

        bool openPort(const std::string &devicePath, speed_t baud = B115200, bool nonBlocking = false) {
            closePort();
            int flags = O_RDWR | O_NOCTTY;
            if (nonBlocking) {
                flags |= O_NONBLOCK;
            }
            fd_ = ::open(devicePath.c_str(), flags);
            if (fd_ < 0) return false;

            termios tio{};
            if (::tcgetattr(fd_, &tio) != 0) {
                closePort();
                return false;
            }
            ::cfmakeraw(&tio);
            ::cfsetispeed(&tio, baud);
            ::cfsetospeed(&tio, baud);
            tio.c_cc[VMIN] = 0;
            tio.c_cc[VTIME] = nonBlocking ? 0 : 2; // 0 for non-blocking poll, 200 ms slice for CLI

            if (::tcsetattr(fd_, TCSANOW, &tio) != 0) {
                closePort();
                return false;
            }
            ::tcflush(fd_, TCIOFLUSH);
            return true;
        }

        void closePort() {
            if (fd_ >= 0) {
                ::close(fd_);
                fd_ = -1;
            }
            buffer_.clear();
        }

        bool isOpen() const { return fd_ >= 0; }

        bool writeAll(const uint8_t *data, size_t len) const {
            size_t sent = 0;
            while (sent < len) {
                const ssize_t n = ::write(fd_, data + sent, len - sent);
                if (n < 0) {
                    if (errno == EINTR) continue;
                    if (errno == EAGAIN || errno == EWOULDBLOCK) continue;
                    return false;
                }
                if (n == 0) return false;
                sent += static_cast<size_t>(n);
            }
            return true;
        }

        bool writeStr(const std::string &s) const {
            return writeAll(reinterpret_cast<const uint8_t *>(s.data()), s.size());
        }

        bool readLine(std::string &outLine, int maxPolls = 25) {
            outLine.clear();
            for (int i = 0; i < maxPolls; ++i) {
                const auto nl = buffer_.find('\n');
                if (nl != std::string::npos) {
                    outLine = buffer_.substr(0, nl);
                    buffer_.erase(0, nl + 1);
                    if (!outLine.empty() && outLine.back() == '\r') outLine.pop_back();
                    return true;
                }
                char tmp[256];
                const ssize_t n = ::read(fd_, tmp, sizeof(tmp));
                if (n > 0) {
                    buffer_.append(tmp, static_cast<size_t>(n));
                } else if (n < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
                    return false;
                }
            }
            return false;
        }

        bool tryReadLine(std::string &outLine) {
            outLine.clear();
            auto nl = buffer_.find('\n');
            if (nl != std::string::npos) {
                outLine = buffer_.substr(0, nl);
                buffer_.erase(0, nl + 1);
                if (!outLine.empty() && outLine.back() == '\r') outLine.pop_back();
                return true;
            }

            char tmp[512];
            while (true) {
                const ssize_t n = ::read(fd_, tmp, sizeof(tmp));
                if (n > 0) {
                    buffer_.append(tmp, static_cast<size_t>(n));
                } else if (n < 0 && errno == EINTR) {
                    continue;
                } else {
                    break;
                }
            }

            nl = buffer_.find('\n');
            if (nl != std::string::npos) {
                outLine = buffer_.substr(0, nl);
                buffer_.erase(0, nl + 1);
                if (!outLine.empty() && outLine.back() == '\r') outLine.pop_back();
                return true;
            }
            return false;
        }

    private:
        int fd_ = -1;
        std::string buffer_;
    };
} // namespace mqrz::kdp