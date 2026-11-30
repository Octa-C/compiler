#include "fixture.hpp"
#include "fold.hpp"

using namespace octac::semantic;
using Status = Folded::Status;

namespace {

    Constant integer(long long value) {
        return Constant{false, value, 0.0};
    }

    Constant real(double value) {
        return Constant{true, 0, value};
    }

}  // namespace

TEST(fold_integer_arithmetic) {
    const Folded sum = foldBinary(Operator::Add, integer(2), integer(3), Scalar::I32);
    CHECK(sum.status == Status::Value);
    CHECK_EQ(sum.value.integer, 5);
    CHECK_EQ(foldBinary(Operator::Subtract, integer(2), integer(5), Scalar::I32).value.integer, -3);
    CHECK_EQ(foldBinary(Operator::Multiply, integer(6), integer(7), Scalar::I32).value.integer, 42);
    CHECK_EQ(foldBinary(Operator::Divide, integer(7), integer(2), Scalar::I32).value.integer, 3);
    CHECK_EQ(foldBinary(Operator::Modulo, integer(7), integer(4), Scalar::I32).value.integer, 3);
}

TEST(fold_integer_division_truncates_toward_zero) {
    CHECK_EQ(foldBinary(Operator::Divide, integer(-7), integer(2), Scalar::I32).value.integer, -3);
    CHECK_EQ(foldBinary(Operator::Modulo, integer(-7), integer(4), Scalar::I32).value.integer, -3);
}

TEST(fold_integer_overflow_gives_the_exact_result) {
    const Folded big = foldBinary(Operator::Add, integer(2147483647), integer(1), Scalar::I32);
    CHECK(big.status == Status::Overflow);
    CHECK_EQ(big.exact, "2147483648");
    const Folded small =
        foldBinary(Operator::Subtract, integer(-2147483647), integer(2), Scalar::I32);
    CHECK(small.status == Status::Overflow);
    CHECK_EQ(small.exact, "-2147483649");
}

TEST(fold_overflow_of_a_64_bit_integer_is_exact_in_128_bits) {
    const Folded product = foldBinary(Operator::Multiply, integer(9223372036854775807LL),
                                      integer(9223372036854775807LL), Scalar::I64);
    CHECK(product.status == Status::Overflow);
    CHECK_EQ(product.exact, "85070591730234615847396907784232501249");
}

TEST(fold_integer_division_by_zero_is_undefined) {
    CHECK(foldBinary(Operator::Divide, integer(1), integer(0), Scalar::I32).status ==
          Status::Undefined);
    CHECK(foldBinary(Operator::Modulo, integer(1), integer(0), Scalar::I32).status ==
          Status::Undefined);
}

TEST(fold_float_arithmetic) {
    const Folded sum = foldBinary(Operator::Add, real(1.5), real(2.25), Scalar::F64);
    CHECK(sum.status == Status::Value);
    CHECK(sum.value.real);
    CHECK_EQ(sum.value.number, 3.75);
    CHECK_EQ(foldBinary(Operator::Divide, real(1.0), real(4.0), Scalar::F64).value.number, 0.25);
}

TEST(fold_float_operations_accept_integer_constants) {
    const Folded sum = foldBinary(Operator::Add, integer(1), real(0.5), Scalar::F64);
    CHECK_EQ(sum.value.number, 1.5);
}

TEST(fold_float_overflow_is_reported_for_the_result_type) {
    const Folded big = foldBinary(Operator::Multiply, real(1e30), real(1e30), Scalar::F32);
    CHECK(big.status == Status::Overflow);
}

TEST(fold_modulo_is_not_defined_for_floats) {
    CHECK(foldBinary(Operator::Modulo, real(1.0), real(2.0), Scalar::F64).status ==
          Status::Undefined);
}

TEST(fold_element_operators_fold_like_the_scalar_ones) {
    CHECK_EQ(
        foldBinary(Operator::ElementMultiply, integer(3), integer(4), Scalar::I32).value.integer,
        12);
    CHECK_EQ(foldBinary(Operator::ElementDivide, integer(9), integer(2), Scalar::I32).value.integer,
             4);
}

TEST(fold_negation) {
    CHECK_EQ(foldNegation(integer(5), Scalar::I32).value.integer, -5);
    CHECK_EQ(foldNegation(real(2.5), Scalar::F64).value.number, -2.5);
}

TEST(fold_negating_the_smallest_integer_of_a_type_overflows) {
    const Folded negated = foldNegation(integer(-2147483648LL), Scalar::I32);
    CHECK(negated.status == Status::Overflow);
    CHECK_EQ(negated.exact, "2147483648");
}
