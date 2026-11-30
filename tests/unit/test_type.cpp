#include "fixture.hpp"

using namespace octac::semantic;

TEST(type_names) {
    CHECK_EQ(typeName(unit::scalarOf(Scalar::I16)), "i16");
    CHECK_EQ(typeName(unit::scalarOf(Scalar::Bool)), "bool");
    CHECK_EQ(typeName(unit::stringType()), "string");
    CHECK_EQ(typeName(unit::vectorOf(Scalar::F32, 3)), "vector<f32, 3>");
    CHECK_EQ(typeName(unit::vectorOf(Scalar::F32, 0)), "vector<f32>");
    CHECK_EQ(typeName(unit::matrixOf(Scalar::I64, 2, 3)), "matrix<i64, 2, 3>");
    CHECK_EQ(typeName(unit::matrixOf(Scalar::I64, 0, 0)), "matrix<i64>");
    CHECK_EQ(typeName(unit::errorType()), "<error>");
}

TEST(type_scalar_names_round_trip) {
    for (const char *name : {"i16", "i32", "i64", "f16", "f32", "f64", "bool"}) {
        CHECK_EQ(scalarName(scalarFromName(name)), name);
    }
}

TEST(type_classification) {
    CHECK(isError(unit::errorType()));
    CHECK(!isError(unit::scalarOf(Scalar::I32)));
    CHECK(isBool(unit::scalarOf(Scalar::Bool)));
    CHECK(!isNumber(unit::scalarOf(Scalar::Bool)));
    CHECK(isNumber(unit::scalarOf(Scalar::F16)));
    CHECK(isInteger(unit::scalarOf(Scalar::I64)));
    CHECK(!isInteger(unit::scalarOf(Scalar::F64)));
    CHECK(isArray(unit::vectorOf(Scalar::I32, 2)));
    CHECK(isArray(unit::matrixOf(Scalar::I32, 2, 2)));
    CHECK(!isArray(unit::stringType()));
    CHECK(hasNumbers(unit::vectorOf(Scalar::F32, 2)));
    CHECK(!hasNumbers(unit::vectorOf(Scalar::Bool, 2)));
    CHECK(hasBools(unit::vectorOf(Scalar::Bool, 2)));
    CHECK(!hasNumbers(unit::stringType()));
}

TEST(type_sizes_must_be_known_for_arrays_only) {
    CHECK(isSized(unit::scalarOf(Scalar::I32)));
    CHECK(isSized(unit::stringType()));
    CHECK(isSized(unit::vectorOf(Scalar::I32, 3)));
    CHECK(!isSized(unit::vectorOf(Scalar::I32, 0)));
    CHECK(isSized(unit::matrixOf(Scalar::I32, 2, 3)));
    CHECK(!isSized(unit::matrixOf(Scalar::I32, 0, 3)));
    CHECK(!isSized(unit::matrixOf(Scalar::I32, 2, 0)));
}

TEST(type_an_unknown_size_matches_any_size) {
    CHECK(sameSize(0, 5));
    CHECK(sameSize(5, 0));
    CHECK(sameSize(5, 5));
    CHECK(!sameSize(4, 5));
    CHECK(sameShape(unit::vectorOf(Scalar::I32, 3), unit::vectorOf(Scalar::F64, 3)));
    CHECK(sameShape(unit::vectorOf(Scalar::I32, 0), unit::vectorOf(Scalar::F64, 3)));
    CHECK(!sameShape(unit::vectorOf(Scalar::I32, 2), unit::vectorOf(Scalar::I32, 3)));
    CHECK(!sameShape(unit::vectorOf(Scalar::I32, 2), unit::matrixOf(Scalar::I32, 1, 2)));
}

TEST(type_merge_takes_the_missing_sizes_from_the_other_type) {
    const Type merged = merge(unit::matrixOf(Scalar::F32, 0, 3), unit::matrixOf(Scalar::F32, 2, 3));
    CHECK_EQ(merged.rows, 2u);
    CHECK_EQ(merged.cols, 3u);
}

TEST(type_element_of_arrays) {
    const Type of_vector = element(unit::vectorOf(Scalar::F32, 4));
    CHECK(unit::is(of_vector, Scalar::F32));
    const Type of_matrix = element(unit::matrixOf(Scalar::I64, 2, 5));
    CHECK(of_matrix.kind == TypeKind::Vector);
    CHECK(of_matrix.scalar == Scalar::I64);
    CHECK_EQ(of_matrix.cols, 5u);
    CHECK(isError(element(unit::scalarOf(Scalar::I32))));
}

TEST(type_widening_and_the_common_type) {
    CHECK(widen(Scalar::I16) == Scalar::I32);
    CHECK(widen(Scalar::F16) == Scalar::F16);
    CHECK(common(Scalar::I16, Scalar::I16) == Scalar::I32);
    CHECK(common(Scalar::I32, Scalar::I64) == Scalar::I64);
    CHECK(common(Scalar::I64, Scalar::F32) == Scalar::F32);
    CHECK(common(Scalar::F16, Scalar::F64) == Scalar::F64);
}

TEST(type_integer_constants_fit_by_value) {
    CHECK(fits(Constant{false, 32767, 0.0}, Scalar::I16));
    CHECK(!fits(Constant{false, 32768, 0.0}, Scalar::I16));
    CHECK(fits(Constant{false, -32768, 0.0}, Scalar::I16));
    CHECK(!fits(Constant{false, -32769, 0.0}, Scalar::I16));
    CHECK(fits(Constant{false, 2147483647, 0.0}, Scalar::I32));
    CHECK(!fits(Constant{false, 2147483648LL, 0.0}, Scalar::I32));
    CHECK(fits(Constant{false, 9223372036854775807LL, 0.0}, Scalar::I64));
}

TEST(type_bool_constants_are_zero_or_one) {
    CHECK(fits(Constant{false, 0, 0.0}, Scalar::Bool));
    CHECK(fits(Constant{false, 1, 0.0}, Scalar::Bool));
    CHECK(!fits(Constant{false, 2, 0.0}, Scalar::Bool));
    CHECK(!fits(Constant{true, 0, 1.0}, Scalar::Bool));
}

TEST(type_real_constants_fit_an_integer_only_when_whole) {
    CHECK(fits(Constant{true, 0, 3.0}, Scalar::I32));
    CHECK(!fits(Constant{true, 0, 3.5}, Scalar::I32));
    CHECK(!fits(Constant{true, 0, 3e10}, Scalar::I32));
}

TEST(type_float_constants_fit_by_range_and_precision) {
    CHECK(fits(Constant{true, 0, 65504.0}, Scalar::F16));
    CHECK(!fits(Constant{true, 0, 65520.0}, Scalar::F16));
    CHECK(fits(Constant{false, 2048, 0.0}, Scalar::F16));
    CHECK(!fits(Constant{false, 2049, 0.0}, Scalar::F16));
    CHECK(fits(Constant{false, 16777216, 0.0}, Scalar::F32));
    CHECK(!fits(Constant{false, 16777217, 0.0}, Scalar::F32));
    CHECK(fits(Constant{true, 0, 1e300}, Scalar::F64));
    CHECK(!fits(Constant{true, 0, 1e300}, Scalar::F32));
}

TEST(type_narrowing_conversions) {
    CHECK(!narrowing(Scalar::I32, Scalar::I32));
    CHECK(narrowing(Scalar::I64, Scalar::I32));
    CHECK(!narrowing(Scalar::I16, Scalar::I32));
    CHECK(narrowing(Scalar::F64, Scalar::F32));
    CHECK(!narrowing(Scalar::F32, Scalar::F64));
    CHECK(narrowing(Scalar::F32, Scalar::I32));
    CHECK(!narrowing(Scalar::I16, Scalar::F32));
    CHECK(narrowing(Scalar::I16, Scalar::F16));
    CHECK(!narrowing(Scalar::I32, Scalar::F64));
    CHECK(narrowing(Scalar::I32, Scalar::F32));
    CHECK(narrowing(Scalar::I64, Scalar::F64));
    CHECK(!narrowing(Scalar::Bool, Scalar::I32));
    CHECK(!narrowing(Scalar::I32, Scalar::Bool));
}

TEST(type_constant_text) {
    CHECK_EQ(constantText(Constant{false, -42, 0.0}), "-42");
    CHECK_EQ(constantText(Constant{true, 0, 2.5}), "2.5");
}
