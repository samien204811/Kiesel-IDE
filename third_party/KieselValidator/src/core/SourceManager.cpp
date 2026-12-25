#include "kiesel/core/SourceManager.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace kiesel::core {
    SourceId SourceManager::addSource(std::string filename, std::string source) {
        if (files.size() >= InvalidSourceId) {
            throw std::overflow_error("Maximum number of source files exceeded.");
        }

        if (source.size() > std::numeric_limits<std::uint32_t>::max()) {
            throw std::length_error("Source file is too large.");
        }

        SourceFile file;

        file.filename = std::move(filename);
        file.content = std::move(source);

        file.lineOffsets.push_back(0);

        for (std::size_t i = 0; i < file.content.size(); ++i) {
            if (file.content[i] == '\n') {
                file.lineOffsets.push_back(static_cast<std::uint32_t>(i + 1));
            }
        }

        const SourceId id = static_cast<SourceId>(files.size());

        files.push_back(std::move(file));

        return id;
    }

    const SourceManager::SourceFile &SourceManager::getFile(SourceId id) const {
        if (id >= files.size()) {
            throw std::out_of_range("Invalid source file identifier.");
        }

        return files[id];
    }

    const std::string &SourceManager::getFilename(SourceId id) const {
        return getFile(id).filename;
    }

    const std::string &SourceManager::getSource(SourceId id) const {
        return getFile(id).content;
    }

    SourceLocation SourceManager::getLocation(SourceId id, std::uint32_t offset) const {
        const SourceFile &file = getFile(id);

        if (offset > file.content.size()) {
            throw std::out_of_range("Source offset exceeds file size.");
        }

        const auto it = std::upper_bound(file.lineOffsets.begin(), file.lineOffsets.end(), offset);

        const std::size_t lineIndex = static_cast<std::size_t>(
            std::distance(file.lineOffsets.begin(), it) - 1);

        const std::uint32_t lineStart = file.lineOffsets[lineIndex];

        return SourceLocation{
            id,
            offset,
            static_cast<std::uint32_t>(lineIndex + 1),
            offset - lineStart + 1
        };
    }

    std::string_view SourceManager::getLine(const SourceLocation &location) const {
        const SourceFile &file = getFile(location.sourceId);

        if (location.offset > file.content.size()) {
            throw std::out_of_range("Invalid source location.");
        }

        const std::size_t lineIndex = static_cast<std::size_t>(location.line - 1);

        if (lineIndex >= file.lineOffsets.size()) {
            throw std::out_of_range("Invalid source line.");
        }

        const std::size_t start = file.lineOffsets[lineIndex];

        const std::size_t end = file.content.find('\n', start);

        const std::size_t length = (end == std::string::npos ? file.content.size() : end) - start;

        std::string_view result(file.content.data() + start, length);

        // Handle Windows CRLF line endings.
        if (!result.empty() && result.back() == '\r') {
            result.remove_suffix(1);
        }

        return result;
    }

    std::uint32_t SourceManager::getSourceSize(SourceId id) const {
        return static_cast<std::uint32_t>(getFile(id).content.size());
    }

    std::size_t SourceManager::getSourceCount() const noexcept {
        return files.size();
    }
} // namespace kiesel::core
