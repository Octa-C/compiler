#include "fold.hpp"

#include <algorithm>
#include <climits>

namespace octac::semantic {

    namespace {

        /// A 128-bit integer, wide enough to hold any sum, difference or product of two i64.
        __extension__ typedef __int128 Wide;
        /// The unsigned 128-bit integer, to print a Wide.
        __extension__ typedef unsigned __int128 UnsignedWide;

        /**
         * @brief Writes a 128-bit integer in decimal.
         *
         * @param value The integer.
         * @return Its digits, with a leading '-' when it is negative.
         */
        std::string decimal(Wide value) {
            UnsignedWide magnitude = value < 0 ? UnsignedWide{0} - static_cast<UnsignedWide>(value)
                                               : static_cast<UnsignedWide>(value);
            std::string text;
            do {
                text.push_back(static_cast<char>('0' + static_cast<int>(magnitude % 10)));
                magnitude /= 10;
            } while (magnitude != 0);
            if (value < 0) {
                text.push_back('-');
            }
            std::reverse(text.begin(), text.end());
            return text;
        }

        /**
         * @brief Gives the value of a constant as a double.
         */
        double real(const Constant &value) {
            return value.real ? value.number : static_cast<double>(value.integer);
        }

        /**
         * @brief Packs an integer computed in 128 bits, if it fits the result type.
         *
         * @param value The exact result.
         * @param result The type the operation is done in.
         * @return The Value outcome, or the Overflow outcome with the exact result.
         */
        Folded packInteger(Wide value, Scalar result) {
            Folded folded;
            if (value >= LLONG_MIN && value <= LLONG_MAX) {
                const Constant constant{false, static_cast<long long>(value), 0.0};
                if (fits(constant, result)) {
                    folded.status = Folded::Status::Value;
                    folded.value = constant;
                    return folded;
                }
            }
            folded.status = Folded::Status::Overflow;
            folded.exact = decimal(value);
            return folded;
        }

        /**
         * @brief Packs a real computed in a double, if it fits the result type.
         *
         * @param value The result.
         * @param result The type the operation is done in.
         * @return The Value outcome, or the Overflow outcome with the result written out.
         */
        Folded packReal(double value, Scalar result) {
            Folded folded;
            const Constant constant{true, 0, value};
            if (fits(constant, result)) {
                folded.status = Folded::Status::Value;
                folded.value = constant;
            } else {
                folded.status = Folded::Status::Overflow;
                folded.exact = constantText(constant);
            }
            return folded;
        }

    }  // namespace

    Folded foldBinary(Operator op, const Constant &left, const Constant &right, Scalar result) {
        if (isFloat(result)) {
            const double x = real(left);
            const double y = real(right);
            switch (op) {
            case Operator::Add:             return packReal(x + y, result);
            case Operator::Subtract:        return packReal(x - y, result);
            case Operator::Multiply:
            case Operator::ElementMultiply: return packReal(x * y, result);
            case Operator::Divide:
            case Operator::ElementDivide:   return packReal(x / y, result);
            case Operator::Modulo:          return Folded{};
            }
            return Folded{};
        }
        const Wide x = left.integer;
        const Wide y = right.integer;
        switch (op) {
        case Operator::Add:             return packInteger(x + y, result);
        case Operator::Subtract:        return packInteger(x - y, result);
        case Operator::Multiply:
        case Operator::ElementMultiply: return packInteger(x * y, result);
        case Operator::Divide:
        case Operator::ElementDivide:   return y == 0 ? Folded{} : packInteger(x / y, result);
        case Operator::Modulo:          return y == 0 ? Folded{} : packInteger(x % y, result);
        }
        return Folded{};
    }

    Folded foldNegation(const Constant &operand, Scalar result) {
        if (operand.real) {
            return packReal(-operand.number, result);
        }
        return packInteger(-static_cast<Wide>(operand.integer), result);
    }

}  // namespace octac::semantic
