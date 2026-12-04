#pragma once

#include <string>

#include "ir.hpp"

namespace octac::ir {

    /**
     * @brief Writes a module in a readable form, for the dump of the IR.
     *
     * @param module The module.
     * @return The text, one instruction per line.
     */
    std::string dump(const Module &module);

}  // namespace octac::ir
