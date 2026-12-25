#include "kiesel/quartz/SymbolTable.hpp"

#include <limits>
#include <utility>

namespace kiesel::quartz {
    SymbolId SymbolTable::declare(
        std::string name,
        std::string moduleName,
        Type type,
        core::SourceRange sourceRange
    ) {
        if (nextId == InvalidSymbolId) {
            return InvalidSymbolId;
        }

        const SymbolId id = nextId++;

        Symbol symbol;
        symbol.id = id;
        symbol.name = std::move(name);
        symbol.moduleName = std::move(moduleName);
        symbol.type = type;
        symbol.sourceRange = sourceRange;

        symbolIndexes.emplace(id, symbols.size());
        symbols.push_back(std::move(symbol));

        return id;
    }

    const Symbol *SymbolTable::find(SymbolId id) const noexcept {
        const auto iterator = symbolIndexes.find(id);

        if (iterator == symbolIndexes.end()) {
            return nullptr;
        }

        return &symbols[iterator->second];
    }

    const std::vector<Symbol> &SymbolTable::getSymbols() const noexcept {
        return symbols;
    }

    void SymbolTable::clear() noexcept {
        nextId = 0;
        symbols.clear();
        symbolIndexes.clear();
    }
} // namespace kiesel::quartz
