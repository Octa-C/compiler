#pragma once

#include <string>

#include "type.hpp"

namespace octac::semantic {

    /**
     * @brief The binary arithmetic operators.
     */
    enum class Operator {
        Add,              ///< +
        Subtract,         ///< -
        Multiply,         ///< *
        Divide,           ///< /
        Modulo,           ///< %
        ElementMultiply,  ///< .*
        ElementDivide     ///< ./
    };

    /**
     * @brief The result of computing an operator on constants.
     */
    struct Folded {
        /// What happened to the computation.
        enum class Status {
            Value,     ///< the exact result fits the result type, and is in @c value
            Overflow,  ///< the exact result does not fit, and is written in @c exact
            Undefined  ///< the result is not defined: an integer division by zero
        };

        Status status = Status::Undefined;  ///< what happened to the computation
        Constant value;                     ///< the result, when the status is Value
        std::string exact;                  ///< the exact result in decimal, for Overflow
    };

    /**
     * @brief Computes an operator on two scalar constants, exactly.
     *
     * The operands are combined in the result type. In an integer type the computation is done
     * without wrapping, so an overflow is detected and its exact value is known. Division
     * truncates toward zero, and a remainder takes the sign of the dividend. In a floating type
     * the computation is done in a double, and the result fits when it is finite and not larger
     * than the largest value of the type. The element-wise operators on scalars compute like
     * their plain forms.
     *
     * @param op The operator.
     * @param left The constant on the left. An integer when @p result is an integer type.
     * @param right The constant on the right. An integer when @p result is an integer type.
     * @param result The type the operation is done in.
     * @return The result, or why there is none. An integer division or remainder by zero is
     *         Undefined, and so is a remainder in a floating type.
     */
    Folded foldBinary(Operator op, const Constant &left, const Constant &right, Scalar result);

    /**
     * @brief Negates a scalar constant, exactly.
     *
     * @param operand The constant. An integer when @p result is an integer type.
     * @param result The type of the negation.
     * @return The result, or the exact value when it does not fit @p result.
     */
    Folded foldNegation(const Constant &operand, Scalar result);

}  // namespace octac::semantic
