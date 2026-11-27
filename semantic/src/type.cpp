#include "type.hpp"

#include <algorithm>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>

namespace octac::semantic {

    bool isError(const Type &type) {
        return type.kind == TypeKind::Error;
    }

    Scalar scalarFromName(const std::string &name) {
        if (name == "i16") {
            return Scalar::I16;
        }
        if (name == "i32") {
            return Scalar::I32;
        }
        if (name == "i64") {
            return Scalar::I64;
        }
        if (name == "f16") {
            return Scalar::F16;
        }
        if (name == "f32") {
            return Scalar::F32;
        }
        if (name == "f64") {
            return Scalar::F64;
        }
        return Scalar::Bool;
    }

    std::string scalarName(Scalar scalar) {
        switch (scalar) {
        case Scalar::I16: return "i16";
        case Scalar::I32: return "i32";
        case Scalar::I64: return "i64";
        case Scalar::F16: return "f16";
        case Scalar::F32: return "f32";
        case Scalar::F64: return "f64";
        default:          return "bool";
        }
    }

    std::string typeName(const Type &type) {
        switch (type.kind) {
        case TypeKind::Scalar: return scalarName(type.scalar);
        case TypeKind::String: return "string";
        case TypeKind::Vector:
            if (type.cols == 0) {
                return "vector<" + scalarName(type.scalar) + ">";
            }
            return "vector<" + scalarName(type.scalar) + ", " + std::to_string(type.cols) + ">";
        case TypeKind::Matrix:
            if (type.rows == 0 && type.cols == 0) {
                return "matrix<" + scalarName(type.scalar) + ">";
            }
            return "matrix<" + scalarName(type.scalar) + ", " + std::to_string(type.rows) + ", " +
                   std::to_string(type.cols) + ">";
        default: return "<error>";
        }
    }

    Type scalarType(Scalar scalar) {
        Type result;
        result.kind = TypeKind::Scalar;
        result.scalar = scalar;
        return result;
    }

    bool isBool(const Type &type) {
        return type.kind == TypeKind::Scalar && type.scalar == Scalar::Bool;
    }

    bool isNumber(const Type &type) {
        return type.kind == TypeKind::Scalar && type.scalar != Scalar::Bool;
    }

    bool isInteger(const Type &type) {
        return isNumber(type) && !isFloat(type.scalar);
    }

    bool isArray(const Type &type) {
        return type.kind == TypeKind::Vector || type.kind == TypeKind::Matrix;
    }

    bool hasNumbers(const Type &type) {
        return (type.kind == TypeKind::Scalar || isArray(type)) && type.scalar != Scalar::Bool;
    }

    bool hasBools(const Type &type) {
        return (type.kind == TypeKind::Scalar || isArray(type)) && type.scalar == Scalar::Bool;
    }

    bool isSized(const Type &type) {
        if (type.kind == TypeKind::Vector) {
            return type.cols != 0;
        }
        return type.kind != TypeKind::Matrix || (type.rows != 0 && type.cols != 0);
    }

    bool sameSize(std::size_t left, std::size_t right) {
        return left == 0 || right == 0 || left == right;
    }

    bool sameShape(const Type &left, const Type &right) {
        return left.kind == right.kind && sameSize(left.rows, right.rows) &&
               sameSize(left.cols, right.cols);
    }

    Type merge(const Type &left, const Type &right) {
        Type result = left;
        if (result.rows == 0) {
            result.rows = right.rows;
        }
        if (result.cols == 0) {
            result.cols = right.cols;
        }
        return result;
    }

    Type element(const Type &array) {
        if (array.kind == TypeKind::Vector) {
            return scalarType(array.scalar);
        }
        Type result;
        if (array.kind == TypeKind::Matrix) {
            result.kind = TypeKind::Vector;
            result.scalar = array.scalar;
            result.cols = array.cols;
        }
        return result;
    }

    bool isFloat(Scalar scalar) {
        return scalar >= Scalar::F16;
    }

    Scalar widen(Scalar scalar) {
        return scalar == Scalar::I16 ? Scalar::I32 : scalar;
    }

    Scalar common(Scalar left, Scalar right) {
        return std::max(widen(left), widen(right));
    }

    namespace {

        /**
         * @brief Gives the range of an integer type.
         *
         * @param scalar i16, i32 or i64.
         * @param low Receives the smallest value.
         * @param high Receives the largest value.
         */
        void range(Scalar scalar, long long &low, long long &high) {
            if (scalar == Scalar::I16) {
                low = INT16_MIN;
                high = INT16_MAX;
            } else if (scalar == Scalar::I32) {
                low = INT32_MIN;
                high = INT32_MAX;
            } else {
                low = LLONG_MIN;
                high = LLONG_MAX;
            }
        }

        /**
         * @brief Gives the largest finite value of a float type.
         *
         * @param scalar f16, f32 or f64.
         * @return 65504 for f16, FLT_MAX for f32, DBL_MAX for f64.
         */
        double largest(Scalar scalar) {
            if (scalar == Scalar::F16) {
                return 65504.0;
            }
            return scalar == Scalar::F32 ? static_cast<double>(FLT_MAX) : DBL_MAX;
        }

        /**
         * @brief Gives the bits of mantissa of a float type, counting the hidden bit.
         *
         * @param scalar f16, f32 or f64.
         * @return 11, 24 or 53.
         */
        int precision(Scalar scalar) {
            if (scalar == Scalar::F16) {
                return 11;
            }
            return scalar == Scalar::F32 ? 24 : 53;
        }

    }  // namespace

    bool fits(const Constant &value, Scalar scalar) {
        if (scalar == Scalar::Bool) {
            return !value.real && (value.integer == 0 || value.integer == 1);
        }
        if (isFloat(scalar)) {
            if (value.real) {
                return std::isfinite(value.number) && std::fabs(value.number) <= largest(scalar);
            }
            // an integer must be exact: its odd part has to fit in the mantissa
            unsigned long long magnitude =
                value.integer < 0 ? 0ULL - static_cast<unsigned long long>(value.integer)
                                  : static_cast<unsigned long long>(value.integer);
            if (static_cast<double>(magnitude) > largest(scalar)) {
                return false;
            }
            while (magnitude != 0 && magnitude % 2 == 0) {
                magnitude /= 2;
            }
            return magnitude <= (1ULL << precision(scalar));
        }
        long long low = 0;
        long long high = 0;
        range(scalar, low, high);
        if (value.real) {
            // a real fits an integer type only when it is whole and in range; 2^63 is exact
            const double limit = 9223372036854775808.0;
            return std::trunc(value.number) == value.number && value.number >= -limit &&
                   value.number < limit && static_cast<long long>(value.number) >= low &&
                   static_cast<long long>(value.number) <= high;
        }
        return value.integer >= low && value.integer <= high;
    }

    bool narrowing(Scalar from, Scalar to) {
        if (from == to || from == Scalar::Bool || to == Scalar::Bool) {
            return false;
        }
        if (isFloat(from) != isFloat(to)) {
            if (isFloat(from)) {
                return true;  // a float loses its fraction in an integer
            }
            // the mantissa holds every i16 from f32 on, and every i32 only in f64
            return !((from == Scalar::I16 && to >= Scalar::F32) ||
                     (from == Scalar::I32 && to == Scalar::F64));
        }
        return from > to;
    }

    std::string constantText(const Constant &value) {
        if (!value.real) {
            return std::to_string(value.integer);
        }
        std::ostringstream text;
        text.precision(std::numeric_limits<double>::digits10);
        text << value.number;
        return text.str();
    }

}  // namespace octac::semantic
