#pragma once

#include "../MqrzBytecode.hpp"

#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace mqrz::kdp {
    struct KdpMessage {
        std::string type; // "PONG", "OK", "LOG", "ERR", or ""
        std::string cmd; // e.g. "UPLOAD", "STOP"
        std::string msg; // e.g. "HALT", "DONE", error text
        std::string path;
        int pc = -1;
        int line = 0;
        std::string raw;
    };

    inline std::string escapeJsonString(const std::string &s) {
        std::string out;
        out.reserve(s.size());

        for (unsigned char c: s) {
            switch (c) {
                case '"': out += "\\\"";
                    break;
                case '\\': out += "\\\\";
                    break;
                case '\n': out += "\\n";
                    break;
                case '\r': out += "\\r";
                    break;
                case '\t': out += "\\t";
                    break;
                default:
                    if (c < 0x20) {
                        constexpr char hex[] = "0123456789abcdef";
                        out += "\\u00";
                        out += hex[c >> 4];
                        out += hex[c & 0x0F];
                    } else {
                        out += static_cast<char>(c);
                    }
            }
        }

        return out;
    }

    inline uint32_t payloadCrc32(const std::vector<uint8_t> &mqbBytes) {
        if (mqbBytes.size() <= 24) return 0u;
        return crc32(mqbBytes.data() + 24, mqbBytes.size() - 24);
    }

    inline std::string makePingFrame() {
        return "{\"cmd\":\"PING\"}\n";
    }

    inline std::string makeUploadHeader(const std::string &name, const std::vector<uint8_t> &mqbBytes) {
        std::ostringstream oss;
        oss << "{\"cmd\":\"UPLOAD\",\"name\":\"" << escapeJsonString(name)
                << "\",\"size\":" << mqbBytes.size()
                << ",\"crc32\":" << payloadCrc32(mqbBytes) << "}\n";
        return oss.str();
    }

    inline std::string makeRunFrame(const std::string &path = "/mqrz/test.mqb", uint32_t tickMs = 300) {
        std::ostringstream oss;
        oss << "{\"cmd\":\"RUN\",\"path\":\"" << escapeJsonString(path)
                << "\",\"tick_ms\":" << tickMs << "}\n";
        return oss.str();
    }

    inline std::string makeStopFrame() {
        return "{\"cmd\":\"STOP\"}\n";
    }

    namespace detail {
        inline std::string extractJsonString(const std::string &src, const std::string &key) {
            const std::string needle = "\"" + key + "\"";
            size_t pos = src.find(needle);
            while (pos != std::string::npos) {
                const size_t colon = src.find(':', pos + needle.size());
                if (colon == std::string::npos) return {};
                const size_t q1 = src.find('"', colon + 1);
                if (q1 == std::string::npos) return {};
                const size_t q2 = src.find('"', q1 + 1);
                if (q2 == std::string::npos) return {};
                return src.substr(q1 + 1, q2 - q1 - 1);
            }
            return {};
        }

        inline int extractJsonInt(const std::string &src, const std::string &key, int fallback) {
            const std::string needle = "\"" + key + "\"";
            const size_t pos = src.find(needle);
            if (pos == std::string::npos) return fallback;
            const size_t colon = src.find(':', pos + needle.size());
            if (colon == std::string::npos) return fallback;
            size_t i = colon + 1;
            while (i < src.size() && (src[i] == ' ' || src[i] == '\t')) ++i;
            bool neg = false;
            if (i < src.size() && src[i] == '-') {
                neg = true;
                ++i;
            }
            if (i >= src.size() || src[i] < '0' || src[i] > '9') return fallback;
            int val = 0;
            while (i < src.size() && src[i] >= '0' && src[i] <= '9') {
                val = val * 10 + (src[i] - '0');
                ++i;
            }
            return neg ? -val : val;
        }
    } // namespace detail

    inline KdpMessage parseKdpLine(const std::string &line) {
        KdpMessage out;
        out.raw = line;
        out.type = detail::extractJsonString(line, "type");
        out.cmd = detail::extractJsonString(line, "cmd");
        out.msg = detail::extractJsonString(line, "msg");
        out.path = detail::extractJsonString(line, "path");
        out.pc = detail::extractJsonInt(line, "pc", -1);
        out.line = detail::extractJsonInt(line, "line", 0);
        return out;
    }
} // namespace mqrz::kdp
