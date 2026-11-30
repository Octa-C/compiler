#pragma once

#include <cstddef>
#include <string>
#include <vector>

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
     * @brief A value the checker knows at compile time, computed only from literals.
     *
     * An integer literal, and arithmetic done in an integer type, gives an integer. A float
     * literal, and arithmetic done in a float type, gives a real. true and false are the
     * integers 1 and 0.
     */
    struct Constant {
        bool real = false;      ///< true for a real, false for an integer
        long long integer = 0;  ///< the value of an integer
        double number = 0.0;    ///< the value of a real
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
        /// The known value of a constant: one for a scalar, every element row by row for an
        /// array literal, and none when the value is not known at compile time.
        std::vector<Constant> values;
    };

    /**
     * @brief Tells whether a type is the Error type.
     *
     * An expression that already has an error gets the Error type, and nothing more is reported
     * about it, so one mistake gives one message.
     *
     * @param type The type to test.
     * @return true for the Error type.
     */
    bool isError(const Type &type);

    /**
     * @brief Reads the spelling of a scalar type token.
     *
     * @param name The lexeme of a SCALAR token, such as "i32".
     * @return The matching Scalar.
     */
    Scalar scalarFromName(const std::string &name);

    /**
     * @brief Spells a scalar type as it is written in OctaC.
     *
     * @param scalar The scalar type.
     * @return Its name, such as "i32".
     */
    std::string scalarName(Scalar scalar);

    /**
     * @brief Spells a type for a diagnostic.
     *
     * @param type The type.
     * @return Its name, such as "vector<i32, 3>", or "<error>" for the Error type.
     */
    std::string typeName(const Type &type);

    /**
     * @brief Makes a scalar type.
     *
     * @param scalar The scalar type.
     * @return A Type of kind Scalar.
     */
    Type scalarType(Scalar scalar);

    /**
     * @brief Tells whether a type is the scalar bool.
     *
     * @param type The type to test.
     * @return true for bool.
     */
    bool isBool(const Type &type);

    /**
     * @brief Tells whether a type is a scalar number.
     *
     * @param type The type to test.
     * @return true for i16, i32, i64, f16, f32 and f64.
     */
    bool isNumber(const Type &type);

    /**
     * @brief Tells whether a type is a scalar integer.
     *
     * @param type The type to test.
     * @return true for i16, i32 and i64.
     */
    bool isInteger(const Type &type);

    /**
     * @brief Tells whether a type is a vector or a matrix.
     *
     * @param type The type to test.
     * @return true for a vector or matrix.
     */
    bool isArray(const Type &type);

    /**
     * @brief Tells whether a type holds numbers.
     *
     * @param type The type to test.
     * @return true for a number, or a vector or matrix of numbers.
     */
    bool hasNumbers(const Type &type);

    /**
     * @brief Tells whether a type holds bools.
     *
     * @param type The type to test.
     * @return true for a bool, or a vector or matrix of bools.
     */
    bool hasBools(const Type &type);

    /**
     * @brief Tells whether every size of a vector or matrix type is known.
     *
     * @param type The type to test.
     * @return false for a vector or matrix with a size that was not written, true otherwise.
     */
    bool isSized(const Type &type);

    /**
     * @brief Tells whether two sizes can be the same. A size of 0 was not written.
     *
     * @param left One size.
     * @param right The other size.
     * @return true if either size is 0 or they are equal.
     */
    bool sameSize(std::size_t left, std::size_t right);

    /**
     * @brief Tells whether two types have the same kind and sizes, ignoring the element type.
     *
     * @param left One type.
     * @param right The other type.
     * @return true if the kinds are equal and every pair of sizes passes sameSize.
     */
    bool sameShape(const Type &left, const Type &right);

    /**
     * @brief Gives the shape that two types of the same shape share.
     *
     * @param left One type. Its element type is kept.
     * @param right The other type, whose sizes are used where @p left has none.
     * @return @p left with every unwritten size taken from @p right.
     */
    Type merge(const Type &left, const Type &right);

    /**
     * @brief Gives the type of one element of a vector or matrix.
     *
     * @param array The vector or matrix.
     * @return The scalar of a vector, a row vector of a matrix, otherwise the Error type.
     */
    Type element(const Type &array);

    /**
     * @brief Tells whether a scalar type is a floating-point type.
     *
     * @param scalar The scalar type.
     * @return true for f16, f32 and f64.
     */
    bool isFloat(Scalar scalar);

    /**
     * @brief Gives the type arithmetic is done in for one operand.
     *
     * i16 is computed as i32, the way C promotes short to int. Every other type is kept.
     *
     * @param scalar A number type.
     * @return The promoted type.
     */
    Scalar widen(Scalar scalar);

    /**
     * @brief Gives the result type of arithmetic on two numbers.
     *
     * @param left The type of the left operand.
     * @param right The type of the right operand.
     * @return The wider of the two promoted types.
     */
    Scalar common(Scalar left, Scalar right);

    /**
     * @brief Tells whether a constant can be stored in a scalar type without changing it.
     *
     * An integer type takes a whole value in its range. A float type takes a real whose
     * magnitude is at most its largest finite value, and an integer it represents exactly, so
     * 4096 fits f16 and 4097 does not. bool takes 0 and 1.
     *
     * @param value The constant.
     * @param scalar The type it is stored in.
     * @return true if the value is kept exactly (or, for a real in a float type, rounded).
     */
    bool fits(const Constant &value, Scalar scalar);

    /**
     * @brief Tells whether converting one number type to another can lose information.
     *
     * Float to integer, a wider type to a narrower one of the same family, and an integer to a
     * float whose mantissa is too short for it (i16 to f16, i32 to f16 or f32, i64 to any float)
     * are narrowing.
     *
     * @param from The type of the value.
     * @param to The type it is converted to.
     * @return true for a narrowing conversion. Conversions with bool are never narrowing: they
     * are not allowed at all.
     */
    bool narrowing(Scalar from, Scalar to);

    /**
     * @brief Writes a constant for a diagnostic.
     *
     * @param value The constant.
     * @return An integer in decimal, a real with up to 15 significant digits.
     */
    std::string constantText(const Constant &value);

}  // namespace octac::semantic
