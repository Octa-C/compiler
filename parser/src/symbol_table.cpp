#include "symbol_table.hpp"

namespace octac::semantic {

    void SymbolTable::enterScope() {
        scopes.emplace_back();
    }

    void SymbolTable::exitScope() {
        scopes.pop_back();
    }

    std::size_t SymbolTable::level() const {
        return scopes.size() - 1;
    }

    void SymbolTable::declare(const Symbol &symbol) {
        scopes.back().emplace(symbol.name, symbol);
    }

    void SymbolTable::setStorage(const std::string &name, ir::ValueId storage) {
        const auto found = scopes.back().find(name);
        if (found != scopes.back().end()) {
            found->second.storage = storage;
        }
    }

    const Symbol *SymbolTable::lookupCurrent(const std::string &name) const {
        const auto found = scopes.back().find(name);
        return found == scopes.back().end() ? nullptr : &found->second;
    }

    const Symbol *SymbolTable::lookup(const std::string &name) const {
        for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {
            const auto found = scope->find(name);
            if (found != scope->end()) {
                return &found->second;
            }
        }
        return nullptr;
    }

}  // namespace octac::semantic
