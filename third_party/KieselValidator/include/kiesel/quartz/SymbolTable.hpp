#pragma once

#include "kiesel/core/SourceLocation.hpp"
#include "kiesel/quartz/Symbol.hpp"
#include "kiesel/quartz/Type.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace kiesel::quartz {
    struct Symbol {
        SymbolId id = InvalidSymbolId;
        std::string name;
        std::string moduleName;
        Type type;
        core::SourceRange sourceRange;
    };

    class SymbolTable {
    public:
        [[nodiscard]]
        SymbolId declare(
            std::string name,
            std::string moduleName,
            Type type,
            core::SourceRange sourceRange
        );

        [[nodiscard]]
        const Symbol *find(SymbolId id) const noexcept;

        [[nodiscard]]
        const std::vector<Symbol> &getSymbols() const noexcept;

        void clear() noexcept;

    private:
        SymbolId nextId = 0;

        std::vector<Symbol> symbols;
        std::unordered_map<SymbolId, std::size_t> symbolIndexes;
    };
} // namespace kiesel::quartz
