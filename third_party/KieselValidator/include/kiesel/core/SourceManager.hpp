#pragma once

#include "kiesel/core/SourceLocation.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace kiesel::core {
    class SourceManager {
    public:
        SourceId addSource(std::string filename, std::string source);

        const std::string &getFilename(SourceId id) const;

        const std::string &getSource(SourceId id) const;

        SourceLocation getLocation(SourceId id, std::uint32_t offset) const;

        std::string_view getLine(const SourceLocation &location) const;

        std::uint32_t getSourceSize(SourceId id) const;

        std::size_t getSourceCount() const noexcept;

    private:
        struct SourceFile {
            std::string filename;
            std::string content;

            // Byte offset at which each line begins.
            std::vector<std::uint32_t> lineOffsets;
        };

        std::vector<SourceFile> files;

        const SourceFile &getFile(SourceId id) const;
    };
} // namespace kiesel::core
