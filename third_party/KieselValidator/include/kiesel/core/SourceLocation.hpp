#pragma once

#include <cstdint>
#include <limits>

namespace kiesel::core {
    using SourceId = std::uint32_t;

    constexpr SourceId InvalidSourceId = std::numeric_limits<SourceId>::max();

    struct SourceLocation {
        SourceId sourceId = InvalidSourceId;

        // Zero-based byte offset in the source file.
        std::uint32_t offset = 0;

        // One-based line and column.
        std::uint32_t line = 1;
        std::uint32_t column = 1;

        bool isValid() const noexcept { return sourceId != InvalidSourceId; }
    };

    struct SourceRange {
        SourceLocation begin;
        SourceLocation end;

        bool isValid() const noexcept { return begin.isValid() && end.isValid(); }
    };
} // namespace kiesel::core
