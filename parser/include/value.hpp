#pragma once

#include "ir.hpp"
#include "type.hpp"

namespace octac::semantic {

    /**
     * @brief The attributes of an expression: its type, and where its value is in the IR.
     *
     * A scalar with a constant value has no IR value until something uses it, and so has an
     * array that is a literal of constants. A value that names a variable or an element has the
     * address of it, so that it can be read or assigned.
     */
    struct Value {
        Type type;                     ///< the type, with the constant value when known
        ir::ValueId ir = ir::kNone;    ///< the IR value, or the address when @c lvalue is set
        bool lvalue = false;           ///< whether @c ir is the address of a scalar to load
        ir::ValueId root = ir::kNone;  ///< the variable this value is part of, if any
        bool grouped = false;          ///< whether the expression was written in parentheses
    };

}  // namespace octac::semantic
