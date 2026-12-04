#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "ir.hpp"
#include "type.hpp"

namespace octac::semantic {

    /**
     * @brief What a Symbol names. Functions are kept apart, as Function records.
     */
    enum class SymbolKind {
        Variable,  ///< a local variable or a loop variable
        Parameter  ///< a parameter of a function
    };

    /**
     * @brief A declared name and what the checker knows about it.
     */
    struct Symbol {
        std::string name;                 ///< the identifier as written
        SymbolKind kind;                  ///< a variable or a parameter
        Type type;                        ///< the declared type
        std::size_t level;                ///< the scope it is declared in; 0 is the function scope
        std::size_t line;                 ///< 1-based line of the declaring identifier
        std::size_t column;               ///< 1-based column of the declaring identifier
        ir::ValueId storage = ir::kNone;  ///< the slot of a scalar, the address of an array
    };

    /**
     * @brief A defined function: what a call must pass and what it gets back.
     */
    struct Function {
        std::vector<Type> params;  ///< the type of each parameter, in order
        Type result;               ///< the return type
        std::size_t line;          ///< 1-based line of the function name
        std::size_t column;        ///< 1-based column of the function name
    };

    /**
     * @brief The names visible at one point of the program, as a stack of scopes.
     *
     * A function body and every braced block opens a scope. Lookup searches from the innermost
     * scope outwards, so an inner declaration shadows an outer one with the same name.
     */
    class SymbolTable {
    public:
        /**
         * @brief Opens a new innermost scope.
         */
        void enterScope();

        /**
         * @brief Closes the innermost scope and forgets the names declared in it.
         */
        void exitScope();

        /**
         * @brief Gives the level of the innermost scope.
         *
         * @return 0 for the function scope, one more for each block inside it.
         */
        std::size_t level() const;

        /**
         * @brief Adds a symbol to the innermost scope.
         *
         * @param symbol The symbol. Its name must not already be in the innermost scope.
         */
        void declare(const Symbol &symbol);

        /**
         * @brief Finds a name in the innermost scope only, to detect a redeclaration.
         *
         * @param name The name to find.
         * @return The symbol, or nullptr when the innermost scope does not declare @p name.
         */
        const Symbol *lookupCurrent(const std::string &name) const;

        /**
         * @brief Finds a name in the innermost scope that declares it.
         *
         * @param name The name to find.
         * @return The symbol, or nullptr when no open scope declares @p name.
         */
        const Symbol *lookup(const std::string &name) const;

        /**
         * @brief Records where a variable of the innermost scope lives in the IR.
         *
         * @param name The name, which the innermost scope must declare.
         * @param storage The slot of a scalar, or the address of an array.
         */
        void setStorage(const std::string &name, ir::ValueId storage);

    private:
        std::vector<std::unordered_map<std::string, Symbol>> scopes;  ///< innermost scope last
    };

}  // namespace octac::semantic
