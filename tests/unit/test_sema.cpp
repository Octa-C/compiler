#include <vector>

#include "fixture.hpp"
#include "outcomes.hpp"

using namespace octac::semantic;
using unit::scalarOf;
using unit::SemaFixture;
using unit::Token;

namespace {

    /**
     * Declares a variable of a type in the current scope, giving it a value of that type.
     */
    void declare(SemaFixture &f, const Type &type, const Token &name, const Token &op) {
        f.sema.initialize(type, name, op, type);
    }

}  // namespace

// ---------------------------------------------------------------- scopes and names

TEST(sema_a_declared_variable_can_be_used) {
    SemaFixture f("x = 1");  // x = 1
    f.sema.enterScope();
    f.sema.initialize(scalarOf(Scalar::I32), f.tokens[0], f.tokens[1], f.sema.literal(f.tokens[2]));
    CHECK(unit::is(f.sema.use(f.tokens[0]), Scalar::I32));
    CHECK_EQ(f.output(), "");
}

TEST(sema_an_undeclared_name_is_an_error) {
    SemaFixture f("y");
    f.sema.enterScope();
    CHECK(isError(f.sema.use(f.tokens[0])));
    CHECK_EQ(f.errors(), 1u);
    CHECK_CONTAINS(f.output(), "t.oc:1:1: error: use of undeclared identifier 'y'");
}

TEST(sema_a_name_declared_twice_in_a_scope_is_an_error_with_a_note) {
    SemaFixture f("x = x =");  // x = x =
    f.sema.enterScope();
    declare(f, scalarOf(Scalar::I32), f.tokens[0], f.tokens[1]);
    declare(f, scalarOf(Scalar::I32), f.tokens[2], f.tokens[3]);
    CHECK_EQ(f.errors(), 1u);
    CHECK_CONTAINS(f.output(), "error: redeclaration of 'x'");
    CHECK_CONTAINS(f.output(), "note: 'x' was first declared here");
}

TEST(sema_an_inner_scope_may_hide_a_name_and_the_outer_one_returns) {
    SemaFixture f("x = x =");
    f.sema.enterScope();
    declare(f, scalarOf(Scalar::I32), f.tokens[0], f.tokens[1]);
    f.sema.enterScope();
    declare(f, scalarOf(Scalar::F64), f.tokens[2], f.tokens[3]);
    CHECK(unit::is(f.sema.use(f.tokens[0]), Scalar::F64));
    f.sema.exitScope();
    CHECK(unit::is(f.sema.use(f.tokens[0]), Scalar::I32));
    CHECK_EQ(f.errors(), 0u);
}

TEST(sema_a_name_is_not_visible_after_its_scope) {
    SemaFixture f("x = x");
    f.sema.enterScope();
    f.sema.enterScope();
    declare(f, scalarOf(Scalar::I32), f.tokens[0], f.tokens[1]);
    f.sema.exitScope();
    CHECK(isError(f.sema.use(f.tokens[2])));
    CHECK_EQ(f.errors(), 1u);
}

TEST(sema_a_parameter_needs_a_known_size) {
    SemaFixture f("v");
    f.sema.enterScope();
    CHECK(isError(f.sema.declareParameter(unit::vectorOf(Scalar::I32, 0), f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: parameter 'v' must have a known size, got 'vector<i32>'");
}

TEST(sema_a_sized_parameter_is_declared_with_its_type) {
    SemaFixture f("v");
    f.sema.enterScope();
    const Type type = unit::matrixOf(Scalar::F32, 2, 3);
    CHECK(f.sema.declareParameter(type, f.tokens[0]).kind == TypeKind::Matrix);
    const Type used = f.sema.use(f.tokens[0]);
    CHECK_EQ(used.rows, 2u);
    CHECK_EQ(used.cols, 3u);
}

// ---------------------------------------------------------------- types and declarations

TEST(sema_scalar_types_come_from_their_name) {
    SemaFixture f("i16 f64 bool");
    CHECK(unit::is(f.sema.makeScalar(f.tokens[0]), Scalar::I16));
    CHECK(unit::is(f.sema.makeScalar(f.tokens[1]), Scalar::F64));
    CHECK(unit::is(f.sema.makeScalar(f.tokens[2]), Scalar::Bool));
    CHECK(f.sema.makeString().kind == TypeKind::String);
}

TEST(sema_vector_and_matrix_types_take_their_sizes) {
    SemaFixture f("f32 4 2 3");  // f32 4 2 3
    const Type vector = f.sema.makeVector(f.tokens[0], &f.tokens[1]);
    CHECK(vector.kind == TypeKind::Vector);
    CHECK_EQ(vector.cols, 4u);
    const Type matrix = f.sema.makeMatrix(f.tokens[0], &f.tokens[2], &f.tokens[3]);
    CHECK_EQ(matrix.rows, 2u);
    CHECK_EQ(matrix.cols, 3u);
    CHECK_EQ(f.output(), "");
}

TEST(sema_a_type_without_sizes_has_unknown_sizes) {
    SemaFixture f("f32");
    const Type vector = f.sema.makeVector(f.tokens[0], nullptr);
    CHECK_EQ(vector.cols, 0u);
    const Type matrix = f.sema.makeMatrix(f.tokens[0], nullptr, nullptr);
    CHECK_EQ(matrix.rows, 0u);
}

TEST(sema_a_dimension_must_be_positive) {
    SemaFixture f("f32 0");
    CHECK(isError(f.sema.makeVector(f.tokens[0], &f.tokens[1])));
    CHECK_CONTAINS(f.output(), "error: dimension must be a positive integer");
}

TEST(sema_an_array_variable_takes_its_unknown_sizes_from_the_value) {
    SemaFixture f("v = [");
    f.sema.enterScope();
    f.sema.initialize(unit::vectorOf(Scalar::I32, 0), f.tokens[0], f.tokens[1],
                      unit::vectorOf(Scalar::I32, 3));
    CHECK_EQ(f.sema.use(f.tokens[0]).cols, 3u);
    CHECK_EQ(f.errors(), 0u);
}

TEST(sema_initializing_a_bool_with_a_number_is_an_error) {
    SemaFixture f("x = 1");
    f.sema.enterScope();
    f.sema.initialize(scalarOf(Scalar::Bool), f.tokens[0], f.tokens[1],
                      f.sema.literal(f.tokens[2]));
    CHECK_CONTAINS(f.output(), "error: cannot convert 'i32' to 'bool' in initialization of 'x'");
}

TEST(sema_a_compound_assignment_is_not_a_declaration) {
    SemaFixture f("x += 1");
    f.sema.enterScope();
    f.sema.initialize(scalarOf(Scalar::I32), f.tokens[0], f.tokens[1], f.sema.literal(f.tokens[2]));
    CHECK_CONTAINS(f.output(), "error: '+=' cannot be used in a declaration");
}

TEST(sema_a_narrowing_conversion_of_a_variable_warns) {
    SemaFixture f("d x =");  // d: f64 parameter, x: f32 variable
    f.sema.enterScope();
    f.sema.declareParameter(scalarOf(Scalar::F64), f.tokens[0]);
    f.sema.initialize(scalarOf(Scalar::F32), f.tokens[1], f.tokens[2], f.sema.use(f.tokens[0]));
    CHECK_EQ(f.errors(), 0u);
    CHECK_EQ(f.warnings(), 1u);
    CHECK_CONTAINS(f.output(), "warning: implicit conversion from 'f64' to 'f32' may lose "
                               "precision in initialization of 'x'");
}

TEST(sema_float_to_integer_and_integer_to_integer_have_their_own_wording) {
    SemaFixture f("d l a b =");
    f.sema.enterScope();
    f.sema.declareParameter(scalarOf(Scalar::F64), f.tokens[0]);
    f.sema.declareParameter(scalarOf(Scalar::I64), f.tokens[1]);
    f.sema.initialize(scalarOf(Scalar::I32), f.tokens[2], f.tokens[4], f.sema.use(f.tokens[0]));
    f.sema.initialize(scalarOf(Scalar::I32), f.tokens[3], f.tokens[4], f.sema.use(f.tokens[1]));
    CHECK_CONTAINS(f.output(), "from 'f64' to 'i32' truncates in initialization of 'a'");
    CHECK_CONTAINS(f.output(), "from 'i64' to 'i32' may truncate in initialization of 'b'");
}

TEST(sema_a_constant_is_judged_by_its_value) {
    SemaFixture f("s = 7 t = 40000");
    f.sema.enterScope();
    f.sema.initialize(scalarOf(Scalar::I16), f.tokens[0], f.tokens[1], f.sema.literal(f.tokens[2]));
    CHECK_EQ(f.warnings(), 0u);
    f.sema.initialize(scalarOf(Scalar::I16), f.tokens[3], f.tokens[4], f.sema.literal(f.tokens[5]));
    CHECK_EQ(f.warnings(), 1u);
    CHECK_CONTAINS(f.output(),
                   "warning: constant 40000 does not fit in 'i16' in initialization of 't'");
}

TEST(sema_an_error_value_gives_no_second_diagnostic) {
    SemaFixture f("x =");
    f.sema.enterScope();
    f.sema.initialize(scalarOf(Scalar::I32), f.tokens[0], f.tokens[1], unit::errorType());
    CHECK_EQ(f.output(), "");
}

TEST(sema_a_name_is_declared_even_when_its_value_has_an_error) {
    SemaFixture f("x = x");
    f.sema.enterScope();
    f.sema.initialize(scalarOf(Scalar::I32), f.tokens[0], f.tokens[1], unit::errorType());
    CHECK(unit::is(f.sema.use(f.tokens[2]), Scalar::I32));
    CHECK_EQ(f.errors(), 0u);
}

TEST(sema_assignment_converts_like_an_initialization) {
    SemaFixture f("x = \"s\"");
    f.sema.enterScope();
    declare(f, scalarOf(Scalar::I32), f.tokens[0], f.tokens[1]);
    f.sema.assign(scalarOf(Scalar::I32), f.tokens[0], f.tokens[1], f.sema.literal(f.tokens[2]));
    CHECK_CONTAINS(f.output(), "error: cannot convert 'string' to 'i32' in assignment to 'x'");
}

TEST(sema_compound_assignment_checks_the_operation) {
    SemaFixture f("x += \"s\"");
    f.sema.enterScope();
    f.sema.assign(scalarOf(Scalar::I32), f.tokens[0], f.tokens[1], f.sema.literal(f.tokens[2]));
    CHECK_CONTAINS(f.output(), "error: invalid operands to '+=' ('i32' and 'string')");
}

// ---------------------------------------------------------------- literals

TEST(sema_literals_have_the_smallest_fitting_type) {
    SemaFixture f("1 3000000000 2.5 true \"s\"");
    CHECK(unit::is(f.sema.literal(f.tokens[0]), Scalar::I32));
    CHECK(unit::is(f.sema.literal(f.tokens[1]), Scalar::I64));
    CHECK(unit::is(f.sema.literal(f.tokens[2]), Scalar::F64));
    CHECK(unit::is(f.sema.literal(f.tokens[3]), Scalar::Bool));
    CHECK(f.sema.literal(f.tokens[4]).kind == TypeKind::String);
}

TEST(sema_a_literal_keeps_its_value) {
    SemaFixture f("7 2.5 true");
    const Type integer = f.sema.literal(f.tokens[0]);
    CHECK_EQ(integer.values.size(), 1u);
    CHECK_EQ(integer.values[0].integer, 7);
    const Type real = f.sema.literal(f.tokens[1]);
    CHECK(real.values[0].real);
    CHECK_EQ(real.values[0].number, 2.5);
    CHECK_EQ(f.sema.literal(f.tokens[2]).values[0].integer, 1);
}

TEST(sema_an_integer_literal_too_large_is_an_error) {
    SemaFixture f("99999999999999999999");
    CHECK(isError(f.sema.literal(f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: integer literal is too large");
}

TEST(sema_a_float_literal_too_large_is_an_error) {
    SemaFixture f("1e999");
    CHECK(isError(f.sema.literal(f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: floating-point literal is too large");
}

// ---------------------------------------------------------------- arithmetic

TEST(sema_arithmetic_on_numbers_gives_the_common_type) {
    SemaFixture f("+ *");
    const Type i32 = scalarOf(Scalar::I32);
    CHECK(unit::is(f.sema.arithmetic(i32, i32, f.tokens[0]), Scalar::I32));
    CHECK(unit::is(f.sema.arithmetic(i32, scalarOf(Scalar::F64), f.tokens[0]), Scalar::F64));
    CHECK(unit::is(f.sema.arithmetic(scalarOf(Scalar::I32), scalarOf(Scalar::I64), f.tokens[1]),
                   Scalar::I64));
    CHECK_EQ(f.output(), "");
}

TEST(sema_arithmetic_widens_i16_to_i32) {
    SemaFixture f("+");
    const Type i16 = scalarOf(Scalar::I16);
    CHECK(unit::is(f.sema.arithmetic(i16, i16, f.tokens[0]), Scalar::I32));
}

TEST(sema_arithmetic_on_bools_is_an_error) {
    SemaFixture f("+");
    const Type b = scalarOf(Scalar::Bool);
    CHECK(isError(f.sema.arithmetic(b, b, f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: invalid operands to '+' ('bool' and 'bool')");
}

TEST(sema_strings_can_be_added_but_not_multiplied) {
    SemaFixture f("+ *");
    CHECK(f.sema.arithmetic(unit::stringType(), unit::stringType(), f.tokens[0]).kind ==
          TypeKind::String);
    CHECK(isError(f.sema.arithmetic(unit::stringType(), unit::stringType(), f.tokens[1])));
    CHECK_EQ(f.errors(), 1u);
}

TEST(sema_modulo_needs_integers) {
    SemaFixture f("%");
    CHECK(unit::is(f.sema.arithmetic(scalarOf(Scalar::I32), scalarOf(Scalar::I32), f.tokens[0]),
                   Scalar::I32));
    CHECK(isError(f.sema.arithmetic(scalarOf(Scalar::F64), scalarOf(Scalar::I32), f.tokens[0])));
}

TEST(sema_constants_are_folded) {
    SemaFixture f("2 + 3");
    const Type sum =
        f.sema.arithmetic(f.sema.literal(f.tokens[0]), f.sema.literal(f.tokens[2]), f.tokens[1]);
    CHECK_EQ(sum.values.size(), 1u);
    CHECK_EQ(sum.values[0].integer, 5);
}

TEST(sema_a_constant_that_overflows_warns_with_its_exact_value) {
    SemaFixture f("2147483647 + 1");
    f.sema.arithmetic(f.sema.literal(f.tokens[0]), f.sema.literal(f.tokens[2]), f.tokens[1]);
    CHECK_EQ(f.warnings(), 1u);
    CHECK_CONTAINS(f.output(), "2147483648");
}

TEST(sema_a_constant_division_by_zero_warns) {
    SemaFixture f("1 / 0");
    f.sema.arithmetic(f.sema.literal(f.tokens[0]), f.sema.literal(f.tokens[2]), f.tokens[1]);
    CHECK_CONTAINS(f.output(), "warning: division by zero");
}

TEST(sema_arrays_are_added_element_by_element) {
    SemaFixture f("+");
    const Type v = unit::vectorOf(Scalar::F32, 3);
    const Type sum = f.sema.arithmetic(v, v, f.tokens[0]);
    CHECK(sum.kind == TypeKind::Vector);
    CHECK_EQ(sum.cols, 3u);
    CHECK_EQ(f.errors(), 0u);
}

TEST(sema_arrays_of_different_sizes_cannot_be_added) {
    SemaFixture f("+");
    CHECK(isError(f.sema.arithmetic(unit::vectorOf(Scalar::I32, 2), unit::vectorOf(Scalar::I32, 3),
                                    f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: dimension mismatch in '+' ('vector<i32, 2>' and "
                               "'vector<i32, 3>')");
}

TEST(sema_a_vector_and_a_matrix_cannot_be_added) {
    SemaFixture f("+");
    CHECK(isError(f.sema.arithmetic(unit::vectorOf(Scalar::I32, 2),
                                    unit::matrixOf(Scalar::I32, 2, 2), f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: invalid operands to '+'");
}

TEST(sema_an_array_scaled_by_a_number_keeps_its_shape) {
    SemaFixture f("* /");
    const Type m = unit::matrixOf(Scalar::F32, 2, 3);
    const Type scaled = f.sema.arithmetic(m, scalarOf(Scalar::I32), f.tokens[0]);
    CHECK_EQ(scaled.rows, 2u);
    CHECK_EQ(scaled.cols, 3u);
    const Type before = f.sema.arithmetic(scalarOf(Scalar::I32), m, f.tokens[0]);
    CHECK_EQ(before.rows, 2u);
    CHECK(isError(f.sema.arithmetic(scalarOf(Scalar::I32), m, f.tokens[1])));
}

TEST(sema_the_matrix_product_takes_the_outer_sizes) {
    SemaFixture f("*");
    const Type product = f.sema.arithmetic(unit::matrixOf(Scalar::F64, 2, 3),
                                           unit::matrixOf(Scalar::F64, 3, 4), f.tokens[0]);
    CHECK(product.kind == TypeKind::Matrix);
    CHECK_EQ(product.rows, 2u);
    CHECK_EQ(product.cols, 4u);
    CHECK_EQ(f.errors(), 0u);
}

TEST(sema_the_matrix_product_needs_matching_inner_sizes) {
    SemaFixture f("*");
    CHECK(isError(f.sema.arithmetic(unit::matrixOf(Scalar::F64, 2, 3),
                                    unit::matrixOf(Scalar::F64, 2, 3), f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: dimension mismatch in '*' ('matrix<f64, 2, 3>' and "
                               "'matrix<f64, 2, 3>')");
}

TEST(sema_a_matrix_times_a_vector_is_a_vector) {
    SemaFixture f("*");
    const Type result = f.sema.arithmetic(unit::matrixOf(Scalar::F32, 2, 3),
                                          unit::vectorOf(Scalar::F32, 3), f.tokens[0]);
    CHECK(result.kind == TypeKind::Vector);
    CHECK_EQ(result.cols, 2u);
}

TEST(sema_a_matrix_times_a_vector_needs_matching_sizes) {
    SemaFixture f("*");
    CHECK(isError(f.sema.arithmetic(unit::matrixOf(Scalar::F32, 2, 3),
                                    unit::vectorOf(Scalar::F32, 4), f.tokens[0])));
}

TEST(sema_element_operators_need_arrays_of_the_same_shape) {
    SemaFixture f(".* ./");
    const Type a = unit::matrixOf(Scalar::I32, 2, 2);
    CHECK(f.sema.arithmetic(a, a, f.tokens[0]).kind == TypeKind::Matrix);
    CHECK(isError(f.sema.arithmetic(a, unit::matrixOf(Scalar::I32, 2, 3), f.tokens[1])));
    CHECK(isError(f.sema.arithmetic(scalarOf(Scalar::I32), scalarOf(Scalar::I32), f.tokens[0])));
}

TEST(sema_an_unknown_size_matches_any_size_in_arithmetic) {
    SemaFixture f("+");
    const Type sum = f.sema.arithmetic(unit::vectorOf(Scalar::I32, 0),
                                       unit::vectorOf(Scalar::I32, 3), f.tokens[0]);
    CHECK_EQ(sum.cols, 3u);
    CHECK_EQ(f.errors(), 0u);
}

TEST(sema_an_operand_with_an_error_gives_no_diagnostic) {
    SemaFixture f("+");
    CHECK(isError(f.sema.arithmetic(unit::errorType(), scalarOf(Scalar::I32), f.tokens[0])));
    CHECK(isError(f.sema.arithmetic(scalarOf(Scalar::Bool), unit::errorType(), f.tokens[0])));
    CHECK_EQ(f.output(), "");
}

TEST(sema_unary_minus_widens_and_folds) {
    SemaFixture f("- 5");
    const Type negated = f.sema.sign(f.sema.literal(f.tokens[1]), f.tokens[0]);
    CHECK(unit::is(negated, Scalar::I32));
    CHECK_EQ(negated.values[0].integer, -5);
    SemaFixture g("-");
    CHECK(unit::is(g.sema.sign(scalarOf(Scalar::I16), g.tokens[0]), Scalar::I32));
}

TEST(sema_unary_plus_keeps_the_value) {
    SemaFixture f("+ 5");
    CHECK_EQ(f.sema.sign(f.sema.literal(f.tokens[1]), f.tokens[0]).values[0].integer, 5);
}

TEST(sema_unary_sign_on_a_bool_or_a_string_is_an_error) {
    SemaFixture f("-");
    CHECK(isError(f.sema.sign(scalarOf(Scalar::Bool), f.tokens[0])));
    CHECK(isError(f.sema.sign(unit::stringType(), f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: invalid operand to unary '-' ('bool')");
}

TEST(sema_unary_sign_keeps_the_type_of_an_array) {
    SemaFixture f("-");
    const Type m = unit::matrixOf(Scalar::I16, 2, 2);
    CHECK(f.sema.sign(m, f.tokens[0]).scalar == Scalar::I16);
}

// ---------------------------------------------------------------- comparisons and logic

TEST(sema_comparing_numbers_gives_a_bool) {
    SemaFixture f("<");
    CHECK(unit::is(f.sema.comparison(scalarOf(Scalar::I32), scalarOf(Scalar::F64), f.tokens[0]),
                   Scalar::Bool));
    CHECK_EQ(f.output(), "");
}

TEST(sema_strings_can_be_compared) {
    SemaFixture f("<");
    CHECK(unit::is(f.sema.comparison(unit::stringType(), unit::stringType(), f.tokens[0]),
                   Scalar::Bool));
}

TEST(sema_bools_can_only_be_compared_with_is) {
    SemaFixture f("< is");
    const Type b = scalarOf(Scalar::Bool);
    CHECK(isError(f.sema.comparison(b, b, f.tokens[0])));
    CHECK(unit::is(f.sema.comparison(b, b, f.tokens[1]), Scalar::Bool));
    CHECK_EQ(f.errors(), 1u);
}

TEST(sema_arrays_cannot_be_compared) {
    SemaFixture f("is");
    const Type v = unit::vectorOf(Scalar::I32, 2);
    CHECK(isError(f.sema.comparison(v, v, f.tokens[0])));
    CHECK_CONTAINS(f.output(),
                   "error: invalid operands to 'is' ('vector<i32, 2>' and 'vector<i32, 2>')");
}

TEST(sema_a_number_and_a_string_cannot_be_compared) {
    SemaFixture f("<");
    CHECK(isError(f.sema.comparison(scalarOf(Scalar::I32), unit::stringType(), f.tokens[0])));
}

TEST(sema_and_or_need_bools) {
    SemaFixture f("and");
    const Type b = scalarOf(Scalar::Bool);
    CHECK(unit::is(f.sema.logical(b, b, f.tokens[0]), Scalar::Bool));
    CHECK(isError(f.sema.logical(b, scalarOf(Scalar::I32), f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: invalid operands to 'and' ('bool' and 'i32')");
}

TEST(sema_not_needs_a_bool) {
    SemaFixture f("not");
    CHECK(unit::is(f.sema.logicalNot(scalarOf(Scalar::Bool), f.tokens[0]), Scalar::Bool));
    CHECK(isError(f.sema.logicalNot(scalarOf(Scalar::I32), f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: invalid operand to 'not' ('i32')");
}

TEST(sema_logic_on_an_error_gives_no_diagnostic) {
    SemaFixture f("and not");
    CHECK(isError(f.sema.logical(unit::errorType(), scalarOf(Scalar::Bool), f.tokens[0])));
    CHECK(isError(f.sema.logicalNot(unit::errorType(), f.tokens[1])));
    CHECK_EQ(f.output(), "");
}

// ---------------------------------------------------------------- arrays

TEST(sema_a_vector_subscript_gives_an_element) {
    SemaFixture f("[");
    CHECK(unit::is(
        f.sema.subscript(unit::vectorOf(Scalar::F32, 3), scalarOf(Scalar::I32), f.tokens[0]),
        Scalar::F32));
}

TEST(sema_a_matrix_subscript_gives_a_row) {
    SemaFixture f("[");
    const Type row =
        f.sema.subscript(unit::matrixOf(Scalar::F32, 2, 5), scalarOf(Scalar::I32), f.tokens[0]);
    CHECK(row.kind == TypeKind::Vector);
    CHECK_EQ(row.cols, 5u);
}

TEST(sema_an_index_must_be_an_integer) {
    SemaFixture f("[");
    f.sema.subscript(unit::vectorOf(Scalar::F32, 3), scalarOf(Scalar::F64), f.tokens[0]);
    CHECK_CONTAINS(f.output(), "error: index must be an integer, got 'f64'");
}

TEST(sema_only_arrays_can_be_subscripted) {
    SemaFixture f("[");
    CHECK(isError(f.sema.subscript(scalarOf(Scalar::I32), scalarOf(Scalar::I32), f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: cannot subscript 'i32'");
}

TEST(sema_transposing_a_matrix_swaps_its_sizes) {
    SemaFixture f("'");
    const Type t = f.sema.transpose(unit::matrixOf(Scalar::I32, 2, 5), f.tokens[0]);
    CHECK_EQ(t.rows, 5u);
    CHECK_EQ(t.cols, 2u);
}

TEST(sema_only_matrices_can_be_transposed) {
    SemaFixture f("'");
    CHECK(isError(f.sema.transpose(unit::vectorOf(Scalar::I32, 3), f.tokens[0])));
    CHECK_CONTAINS(f.output(), "error: cannot transpose 'vector<i32, 3>'");
}

TEST(sema_an_array_literal_of_scalars_is_a_vector) {
    SemaFixture f("[");
    const std::vector<Type> items{scalarOf(Scalar::I32), scalarOf(Scalar::I32),
                                  scalarOf(Scalar::I32)};
    const Type v = f.sema.arrayLiteral(f.tokens[0], items);
    CHECK(v.kind == TypeKind::Vector);
    CHECK_EQ(v.cols, 3u);
    CHECK(v.scalar == Scalar::I32);
}

TEST(sema_an_array_literal_of_vectors_is_a_matrix) {
    SemaFixture f("[");
    const std::vector<Type> rows{unit::vectorOf(Scalar::I32, 3), unit::vectorOf(Scalar::I32, 3)};
    const Type m = f.sema.arrayLiteral(f.tokens[0], rows);
    CHECK(m.kind == TypeKind::Matrix);
    CHECK_EQ(m.rows, 2u);
    CHECK_EQ(m.cols, 3u);
}

TEST(sema_an_array_literal_takes_the_widest_element_type) {
    SemaFixture f("[");
    const Type v = f.sema.arrayLiteral(f.tokens[0], {scalarOf(Scalar::I32), scalarOf(Scalar::F64)});
    CHECK(v.scalar == Scalar::F64);
}

TEST(sema_an_array_literal_keeps_the_values_when_all_are_constants) {
    SemaFixture f("[ 1 2");
    const Type v = f.sema.arrayLiteral(f.tokens[0],
                                       {f.sema.literal(f.tokens[1]), f.sema.literal(f.tokens[2])});
    CHECK_EQ(v.values.size(), 2u);
    CHECK_EQ(v.values[1].integer, 2);
}

TEST(sema_an_empty_array_literal_is_an_error) {
    SemaFixture f("[");
    CHECK(isError(f.sema.arrayLiteral(f.tokens[0], {})));
    CHECK_CONTAINS(f.output(), "error: empty array literal");
}

TEST(sema_the_rows_of_an_array_literal_need_one_length) {
    SemaFixture f("[");
    const Type m = f.sema.arrayLiteral(
        f.tokens[0], {unit::vectorOf(Scalar::I32, 2), unit::vectorOf(Scalar::I32, 3)});
    CHECK(isError(m));
    CHECK_CONTAINS(f.output(), "error: dimension mismatch in array literal");
}

TEST(sema_an_array_literal_cannot_mix_bools_and_numbers_or_scalars_and_vectors) {
    SemaFixture f("[");
    CHECK(
        isError(f.sema.arrayLiteral(f.tokens[0], {scalarOf(Scalar::I32), scalarOf(Scalar::Bool)})));
    CHECK(isError(
        f.sema.arrayLiteral(f.tokens[0], {scalarOf(Scalar::I32), unit::vectorOf(Scalar::I32, 2)})));
    CHECK(isError(f.sema.arrayLiteral(f.tokens[0], {unit::stringType()})));
    CHECK_EQ(f.errors(), 3u);
}

TEST(sema_an_array_literal_with_an_error_element_is_an_error_without_a_diagnostic) {
    SemaFixture f("[");
    CHECK(isError(f.sema.arrayLiteral(f.tokens[0], {scalarOf(Scalar::I32), unit::errorType()})));
    CHECK_EQ(f.output(), "");
}

// ---------------------------------------------------------------- functions and calls

namespace {

    /**
     * Defines `function f(i32 a) -> i32` and leaves the function.
     */
    void defineIdentity(SemaFixture &f, const Token &name, const Token &parameter) {
        f.sema.beginFunction();
        f.sema.enterScope();
        f.sema.declareParameter(scalarOf(Scalar::I32), parameter);
        f.sema.defineFunction(name, {scalarOf(Scalar::I32)}, scalarOf(Scalar::I32));
        f.sema.exitScope();
        f.sema.endFunction(name, name, Returns);
    }

}  // namespace

TEST(sema_a_call_gives_the_result_type) {
    SemaFixture f("f a f");
    defineIdentity(f, f.tokens[0], f.tokens[1]);
    CHECK(unit::is(f.sema.call(f.tokens[2], {scalarOf(Scalar::I32)}), Scalar::I32));
    CHECK_EQ(f.output(), "");
}

TEST(sema_a_function_can_call_itself) {
    SemaFixture f("f a");
    f.sema.beginFunction();
    f.sema.enterScope();
    f.sema.defineFunction(f.tokens[0], {}, scalarOf(Scalar::I32));
    CHECK(unit::is(f.sema.call(f.tokens[0], {}), Scalar::I32));
    CHECK_EQ(f.errors(), 0u);
}

TEST(sema_a_call_with_the_wrong_number_of_arguments_is_an_error) {
    SemaFixture f("f a f");
    defineIdentity(f, f.tokens[0], f.tokens[1]);
    CHECK(unit::is(f.sema.call(f.tokens[2], {}), Scalar::I32));
    CHECK_CONTAINS(f.output(), "error: 'f' expects 1 argument, got 0");
    f.sema.call(f.tokens[2], {scalarOf(Scalar::I32), scalarOf(Scalar::I32)});
    CHECK_CONTAINS(f.output(), "error: 'f' expects 1 argument, got 2");
}

TEST(sema_an_argument_is_converted_to_the_parameter_type) {
    SemaFixture f("f a f");
    defineIdentity(f, f.tokens[0], f.tokens[1]);
    f.sema.call(f.tokens[2], {unit::stringType()});
    CHECK_CONTAINS(f.output(), "error: cannot convert 'string' to 'i32' in argument 1 of 'f'");
}

TEST(sema_a_narrowing_argument_warns) {
    SemaFixture f("f a f");
    defineIdentity(f, f.tokens[0], f.tokens[1]);
    f.sema.call(f.tokens[2], {scalarOf(Scalar::I64)});
    CHECK_EQ(f.errors(), 0u);
    CHECK_EQ(f.warnings(), 1u);
}

TEST(sema_calling_an_undeclared_function_is_an_error) {
    SemaFixture f("g");
    CHECK(isError(f.sema.call(f.tokens[0], {})));
    CHECK_CONTAINS(f.output(), "error: call to undeclared function 'g'");
}

TEST(sema_a_variable_cannot_be_called) {
    SemaFixture f("x = x");
    f.sema.enterScope();
    declare(f, scalarOf(Scalar::I32), f.tokens[0], f.tokens[1]);
    CHECK(isError(f.sema.call(f.tokens[2], {})));
    CHECK_CONTAINS(f.output(), "error: called object 'x' is not a function");
}

TEST(sema_a_function_cannot_be_used_as_a_variable) {
    SemaFixture f("f a f");
    defineIdentity(f, f.tokens[0], f.tokens[1]);
    f.sema.enterScope();
    CHECK(isError(f.sema.use(f.tokens[2])));
    CHECK_CONTAINS(f.output(), "error: 'f' is a function, not a variable");
}

TEST(sema_main_cannot_be_called) {
    SemaFixture f("main");
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[0], {}, scalarOf(Scalar::I32));
    CHECK(isError(f.sema.call(f.tokens[0], {})));
    CHECK_CONTAINS(f.output(), "error: 'main' cannot be called");
}

TEST(sema_a_function_defined_twice_is_an_error_with_a_note) {
    SemaFixture f("f f");
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[0], {}, scalarOf(Scalar::I32));
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[1], {}, scalarOf(Scalar::I32));
    CHECK_CONTAINS(f.output(), "error: redefinition of function 'f'");
    CHECK_CONTAINS(f.output(), "note: 'f' was first defined here");
}

TEST(sema_main_must_have_no_parameters_and_return_i32) {
    SemaFixture f("main main main");
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[0], {scalarOf(Scalar::I32)}, scalarOf(Scalar::I32));
    CHECK_CONTAINS(f.output(), "error: 'main' must have no parameters and return 'i32'");
    SemaFixture g("main");
    g.sema.beginFunction();
    g.sema.defineFunction(g.tokens[0], {}, scalarOf(Scalar::I64));
    CHECK_EQ(g.errors(), 1u);
}

TEST(sema_a_return_type_needs_a_known_size) {
    SemaFixture f("f");
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[0], {}, unit::vectorOf(Scalar::I32, 0));
    CHECK_CONTAINS(f.output(), "error: return type of 'f' must have a known size");
}

TEST(sema_a_return_value_is_converted_to_the_return_type) {
    SemaFixture f("f return");
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[0], {}, scalarOf(Scalar::I32));
    f.sema.returnStatement(unit::stringType(), f.tokens[1]);
    CHECK_CONTAINS(f.output(), "error: cannot convert 'string' to 'i32' in return from 'f'");
}

TEST(sema_a_function_that_can_end_without_returning_warns_except_main) {
    SemaFixture f("f }");
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[0], {}, scalarOf(Scalar::I32));
    f.sema.endFunction(f.tokens[0], f.tokens[1], Next);
    CHECK_EQ(f.warnings(), 1u);
    CHECK_CONTAINS(f.output(),
                   "warning: control reaches the end of function 'f' without returning a value");
    SemaFixture g("main }");
    g.sema.beginFunction();
    g.sema.defineFunction(g.tokens[0], {}, scalarOf(Scalar::I32));
    g.sema.endFunction(g.tokens[0], g.tokens[1], Next);
    CHECK_EQ(g.warnings(), 0u);
}

TEST(sema_a_function_that_always_returns_does_not_warn) {
    SemaFixture f("f }");
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[0], {}, scalarOf(Scalar::I32));
    f.sema.endFunction(f.tokens[0], f.tokens[1], Returns);
    CHECK_EQ(f.output(), "");
}

TEST(sema_a_program_needs_a_main_function) {
    SemaFixture f("f }");
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[0], {}, scalarOf(Scalar::I32));
    f.sema.endFunction(f.tokens[0], f.tokens[1], Returns);
    f.sema.endProgram();
    CHECK_CONTAINS(f.output(), "error: program has no 'main' function");
    SemaFixture g("main }");
    g.sema.beginFunction();
    g.sema.defineFunction(g.tokens[0], {}, scalarOf(Scalar::I32));
    g.sema.endFunction(g.tokens[0], g.tokens[1], Returns);
    g.sema.endProgram();
    CHECK_EQ(g.output(), "");
}

TEST(sema_an_empty_program_reports_nothing_more) {
    SemaFixture f("");
    f.sema.endProgram();
    CHECK_EQ(f.output(), "");
}

TEST(sema_a_syntax_error_in_a_body_hides_undeclared_names_until_the_next_function) {
    SemaFixture f("f y g y");
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[0], {}, scalarOf(Scalar::I32));
    f.sema.syntaxError();
    f.sema.use(f.tokens[1]);
    CHECK_EQ(f.errors(), 0u);
    f.sema.beginFunction();
    f.sema.defineFunction(f.tokens[2], {}, scalarOf(Scalar::I32));
    f.sema.use(f.tokens[3]);
    CHECK_EQ(f.errors(), 1u);
}

TEST(sema_a_syntax_error_in_a_header_hides_undeclared_functions) {
    SemaFixture f("g");
    f.sema.beginFunction();
    f.sema.syntaxError();
    f.sema.call(f.tokens[0], {});
    CHECK_EQ(f.errors(), 0u);
}

// ---------------------------------------------------------------- statements

TEST(sema_a_condition_must_be_a_bool) {
    SemaFixture f("if");
    f.sema.condition(scalarOf(Scalar::Bool), f.tokens[0]);
    CHECK_EQ(f.output(), "");
    f.sema.condition(scalarOf(Scalar::I32), f.tokens[0]);
    CHECK_CONTAINS(f.output(), "error: condition must be 'bool', got 'i32'");
}

TEST(sema_a_condition_with_an_error_gives_no_second_diagnostic) {
    SemaFixture f("if");
    f.sema.condition(unit::errorType(), f.tokens[0]);
    CHECK_EQ(f.output(), "");
}

TEST(sema_break_needs_a_loop_or_a_caseof) {
    SemaFixture f("break break");
    CHECK_EQ(f.sema.breakStatement(f.tokens[0]), Next);
    CHECK_CONTAINS(f.output(), "error: 'break' is not inside a loop or caseof");
    f.sema.enterLoop();
    CHECK_EQ(f.sema.breakStatement(f.tokens[1]), Breaks);
    f.sema.exitLoop();
    CHECK_EQ(f.errors(), 1u);
}

TEST(sema_break_is_allowed_in_a_caseof) {
    SemaFixture f("break");
    f.sema.enterCaseof(scalarOf(Scalar::I32));
    CHECK_EQ(f.sema.breakStatement(f.tokens[0]), Breaks);
    f.sema.exitCaseof();
    CHECK_EQ(f.errors(), 0u);
}

TEST(sema_continue_needs_a_loop_and_a_caseof_does_not_count) {
    SemaFixture f("continue continue");
    f.sema.enterCaseof(scalarOf(Scalar::I32));
    CHECK_EQ(f.sema.continueStatement(f.tokens[0]), Next);
    f.sema.exitCaseof();
    CHECK_CONTAINS(f.output(), "error: 'continue' is not inside a loop");
    f.sema.enterLoop();
    CHECK_EQ(f.sema.continueStatement(f.tokens[1]), Continues);
    f.sema.exitLoop();
    CHECK_EQ(f.errors(), 1u);
}

TEST(sema_loops_nest) {
    SemaFixture f("break");
    f.sema.enterLoop();
    f.sema.enterLoop();
    f.sema.exitLoop();
    CHECK_EQ(f.sema.breakStatement(f.tokens[0]), Breaks);
    f.sema.exitLoop();
    CHECK_EQ(f.errors(), 0u);
}

TEST(sema_unreachable_code_warns) {
    SemaFixture f("x");
    f.sema.unreachable(f.tokens[0]);
    CHECK_CONTAINS(f.output(), "warning: unreachable code");
}

TEST(sema_a_caseof_value_must_be_a_scalar_or_a_string) {
    SemaFixture f("caseof");
    CHECK(unit::is(f.sema.caseSubject(scalarOf(Scalar::I32), f.tokens[0]), Scalar::I32));
    CHECK(f.sema.caseSubject(unit::stringType(), f.tokens[0]).kind == TypeKind::String);
    CHECK(isError(f.sema.caseSubject(unit::vectorOf(Scalar::I32, 2), f.tokens[0])));
    CHECK_CONTAINS(f.output(),
                   "error: caseof value must be a scalar or a string, got 'vector<i32, 2>'");
}

TEST(sema_a_case_label_that_repeats_an_earlier_one_is_an_error) {
    SemaFixture f("1 1");
    f.sema.enterCaseof(scalarOf(Scalar::I32));
    f.sema.caseLabel(f.tokens[0], nullptr);
    CHECK_EQ(f.errors(), 0u);
    f.sema.caseLabel(f.tokens[1], nullptr);
    CHECK_CONTAINS(f.output(), "error: duplicate case label '1'");
    f.sema.exitCaseof();
}

TEST(sema_a_signed_case_label_is_one_label) {
    SemaFixture f("- 1 1");
    f.sema.enterCaseof(scalarOf(Scalar::I32));
    f.sema.caseLabel(f.tokens[0], &f.tokens[1]);
    f.sema.caseLabel(f.tokens[2], nullptr);
    CHECK_EQ(f.errors(), 0u);
    f.sema.exitCaseof();
}

TEST(sema_a_case_label_must_match_the_value) {
    SemaFixture f("\"s\"");
    f.sema.enterCaseof(scalarOf(Scalar::I32));
    f.sema.caseLabel(f.tokens[0], nullptr);
    CHECK_EQ(f.errors(), 1u);
    CHECK_CONTAINS(f.output(), "error: case label '\"s\"' cannot be compared with 'i32'");
    f.sema.exitCaseof();
}

TEST(sema_string_case_labels_are_compared_by_their_text) {
    SemaFixture f("\"a\" \"a\" \"b\"");
    f.sema.enterCaseof(unit::stringType());
    f.sema.caseLabel(f.tokens[0], nullptr);
    f.sema.caseLabel(f.tokens[1], nullptr);
    CHECK_EQ(f.errors(), 1u);
    f.sema.caseLabel(f.tokens[2], nullptr);
    CHECK_EQ(f.errors(), 1u);
    f.sema.exitCaseof();
}

TEST(sema_a_case_label_that_does_not_fit_the_value_warns) {
    SemaFixture f("70000");
    f.sema.enterCaseof(scalarOf(Scalar::I16));
    f.sema.caseLabel(f.tokens[0], nullptr);
    CHECK_EQ(f.warnings(), 1u);
    CHECK_CONTAINS(f.output(), "constant 70000 does not fit in 'i16' in case label");
    f.sema.exitCaseof();
}

TEST(sema_the_labels_of_a_nested_caseof_are_separate) {
    SemaFixture f("1 1");
    f.sema.enterCaseof(scalarOf(Scalar::I32));
    f.sema.caseLabel(f.tokens[0], nullptr);
    f.sema.enterCaseof(scalarOf(Scalar::I32));
    f.sema.caseLabel(f.tokens[1], nullptr);
    f.sema.exitCaseof();
    f.sema.exitCaseof();
    CHECK_EQ(f.errors(), 0u);
}

// ---------------------------------------------------------------- loops

TEST(sema_a_for_loop_over_bounds_has_an_integer_variable) {
    SemaFixture f("i = 1 ... 5");
    f.sema.enterScope();
    const Type loop =
        f.sema.forBounds(scalarOf(Scalar::I32), f.tokens[0], f.tokens[1],
                         f.sema.literal(f.tokens[2]), f.tokens[3], f.sema.literal(f.tokens[4]));
    CHECK(unit::is(loop, Scalar::I32));
    CHECK_EQ(f.output(), "");
}

TEST(sema_a_loop_variable_must_be_an_integer) {
    SemaFixture f("i = 1 ... 5");
    f.sema.enterScope();
    f.sema.forBounds(scalarOf(Scalar::F32), f.tokens[0], f.tokens[1], f.sema.literal(f.tokens[2]),
                     f.tokens[3], f.sema.literal(f.tokens[4]));
    CHECK_CONTAINS(f.output(), "error: loop variable 'i' must have an integer type, got 'f32'");
}

TEST(sema_a_bound_is_converted_to_the_loop_variable) {
    SemaFixture f("i = 1 ... \"s\"");
    f.sema.enterScope();
    f.sema.forBounds(scalarOf(Scalar::I32), f.tokens[0], f.tokens[1], f.sema.literal(f.tokens[2]),
                     f.tokens[3], f.sema.literal(f.tokens[4]));
    CHECK_CONTAINS(f.output(), "error: cannot convert 'string' to 'i32' in bound of 'i'");
}

TEST(sema_a_for_loop_over_elements_gives_the_element_type) {
    SemaFixture f("x in");
    f.sema.enterScope();
    const Type vector = f.sema.forElements(scalarOf(Scalar::F32), f.tokens[0], f.tokens[1],
                                           unit::vectorOf(Scalar::F32, 4));
    CHECK(unit::is(vector, Scalar::F32));
    const Type matrix = f.sema.forElements(unit::vectorOf(Scalar::F32, 0), f.tokens[0], f.tokens[1],
                                           unit::matrixOf(Scalar::F32, 2, 4));
    CHECK(matrix.kind == TypeKind::Vector);
    CHECK_EQ(matrix.cols, 4u);
    CHECK_EQ(f.output(), "");
}

TEST(sema_only_arrays_can_be_looped_over) {
    SemaFixture f("x in");
    f.sema.enterScope();
    f.sema.forElements(scalarOf(Scalar::I32), f.tokens[0], f.tokens[1], scalarOf(Scalar::I32));
    CHECK_CONTAINS(f.output(), "error: cannot loop over 'i32'");
}

TEST(sema_the_loop_variable_is_declared_in_the_loop_scope) {
    SemaFixture f("i i");
    f.sema.enterScope();
    f.sema.declareLoopVariable(scalarOf(Scalar::I32), f.tokens[0]);
    CHECK(unit::is(f.sema.use(f.tokens[1]), Scalar::I32));
    f.sema.exitScope();
    CHECK(isError(f.sema.use(f.tokens[1])));
}
