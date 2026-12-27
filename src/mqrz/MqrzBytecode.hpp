#pragma once

#include <cstdint>
#include <fstream>
#include <vector>
#include <cstddef>
#include <string>

namespace mqrz {
    enum class Op : uint8_t {
        Nop = 0x01,
        LoadConst = 0x02,
        ReadPin = 0x03,
        WritePin = 0x04,
        Jmp = 0x05,
        JmpIfZero = 0x06,
        Pause = 0x07,
        Halt = 0xFF,
        CmpEq = 0x08,
        CmpNe = 0x09,
        CmpLt = 0x0A,
        CmpGt = 0x0B,
        CmpLe = 0x0C,
        CmpGe = 0x0D,
        DisplayInit = 0x10,
        DisplayClear = 0x11,
        DisplayText = 0x12,
        DisplayShow = 0x13
    };

    struct PinDecl {
        uint16_t portId = 0;
        uint8_t kind = 1; // 0=in, 1=out, 2=event
        uint8_t gpio = 2;
    };

    struct ConstDecl {
        uint8_t tag = 1; // 0=bool, 1=i32
        int32_t value = 0;
    };

    struct Program {
        std::vector<PinDecl> pins;
        std::vector<ConstDecl> consts;
        std::vector<uint32_t> code;
        std::vector<uint32_t> lines;
        std::vector<std::string> strings;
    };

    inline uint32_t packInst(Op op, uint8_t a, uint16_t b) {
        return static_cast<uint32_t>(op)
               | (static_cast<uint32_t>(a) << 8)
               | (static_cast<uint32_t>(b) << 16);
    }

    inline uint16_t packCompareOperands(
        uint8_t leftRegister,
        uint8_t rightRegister
    ) {
        return static_cast<uint16_t>(leftRegister) |
               (static_cast<uint16_t>(rightRegister) << 8);
    }

    inline uint32_t crc32(const uint8_t *data, size_t len) {
        uint32_t crc = 0xFFFFFFFFu;
        for (size_t i = 0; i < len; ++i) {
            crc ^= data[i];
            for (int b = 0; b < 8; ++b) {
                crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
            }
        }
        return ~crc;
    }

    inline void writeLe(std::vector<uint8_t> &out, uint16_t v) {
        out.push_back(static_cast<uint8_t>(v & 0xFFu));
        out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    }

    inline void writeLe(std::vector<uint8_t> &out, uint32_t v) {
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFFu));
    }

    constexpr uint16_t kMqbVersion1 = 1;
    constexpr uint16_t kMqbVersion2 = 2;

    constexpr uint16_t kFlagSourceLines = 0x0001;
    constexpr uint16_t kFlagStringTable = 0x0002;

    constexpr size_t kMaxStringCount = 4096;
    constexpr size_t kMaxStringBytes = 65535;

    inline std::vector<uint8_t> serialize(const Program &p) {
        if (!p.lines.empty() && p.lines.size() != p.code.size()) {
            return {};
        }

        if (p.strings.size() > kMaxStringCount) {
            return {};
        }

        std::vector<uint8_t> body;

        for (const auto &pin: p.pins) {
            writeLe(body, pin.portId);
            body.push_back(pin.kind);
            body.push_back(pin.gpio);
        }

        for (const auto &c: p.consts) {
            body.push_back(c.tag);
            body.push_back(0);
            body.push_back(0);
            body.push_back(0);
            writeLe(body, static_cast<uint32_t>(c.value));
        }

        for (uint32_t w: p.code) {
            writeLe(body, w);
        }

        for (uint32_t ln: p.lines) {
            writeLe(body, ln);
        }

        for (const auto &str: p.strings) {
            if (str.size() > kMaxStringBytes) {
                return {};
            }

            writeLe(body, static_cast<uint16_t>(str.size()));

            body.insert(
                body.end(),
                str.begin(),
                str.end()
            );
        }

        uint16_t flags = 0;

        if (!p.lines.empty()) {
            flags |= kFlagSourceLines;
        }

        if (!p.strings.empty()) {
            flags |= kFlagStringTable;
        }

        const uint16_t version =
                p.strings.empty() ? kMqbVersion1 : kMqbVersion2;

        std::vector<uint8_t> out;
        out.reserve(24 + body.size());

        out.insert(out.end(), {'M', 'Q', 'B', '\0'});

        writeLe(out, version);
        writeLe(out, flags);

        writeLe(out, static_cast<uint32_t>(p.pins.size()));
        writeLe(out, static_cast<uint32_t>(p.consts.size()));
        writeLe(out, static_cast<uint32_t>(p.code.size()));

        writeLe(out, crc32(body.data(), body.size()));

        out.insert(out.end(), body.begin(), body.end());

        return out;
    }

    inline bool writeFile(const std::string &path, const Program &p) {
        const auto bytes = serialize(p);
        if (bytes.empty()) return false;
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(reinterpret_cast<const char *>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
        return static_cast<bool>(f);
    }
} // namespace mqrz
