#pragma once

#include <cstddef>
#include <string>

namespace octac::semantic {

    /**
     * @brief The scalar types, listed in widening order after bool.
     *
     * Because the numbers are declared in the order i16 < i32 < i64 < f16 < f32 < f64, comparing
     * two of them with < tells which one is wider.
     */
    enum class Scalar { Bool, I16, I32, I64, F16, F32, F64 };

    /**
     * @brief The kinds of type an OctaC value can have.
     */
    enum class TypeKind {
        Scalar,  ///< bool, i16, i32, i64, f16, f32 or f64
        String,  ///< string
        Vector,  ///< vector<s> or vector<s, n>
        Matrix,  ///< matrix<s> or matrix<s, r, c>
        Error    ///< the type of an expression that already has a diagnostic
    };

    /**
     * @brief The type of a variable, parameter, return value or expression.
     *
     * A dimension of 0 means the size was not written, as in `vector<i32>`.
     */
    struct Type {
        TypeKind kind = TypeKind::Error;  ///< what kind of type this is
        Scalar scalar = Scalar::Bool;     ///< the element type of a Scalar, Vector or Matrix
        std::size_t rows = 0;             ///< the rows of a matrix
        std::size_t cols = 0;             ///< the length of a vector, the columns of a matrix
    };

    /**
     * @brief Reads the spelling of a scalar type token.
     *
     * @param name The lexeme of a SCALAR token, such as "i32".
     * @return The matching Scalar.
     */
    Scalar scalarFromName(const std::string &name);

}  // namespace octac::semantic
