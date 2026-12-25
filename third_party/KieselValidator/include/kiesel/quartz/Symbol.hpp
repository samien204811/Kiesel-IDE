#pragma once

#include <cstdint>
#include <limits>

namespace kiesel::quartz {
    using SymbolId = std::uint32_t;

    inline constexpr SymbolId InvalidSymbolId =
            std::numeric_limits<SymbolId>::max();
} // namespace kiesel::quartz
