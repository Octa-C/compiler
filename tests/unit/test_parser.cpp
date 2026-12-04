#include <sstream>

#include "fixture.hpp"
#include "outcomes.hpp"
#include "parser.hpp"
#include "recorder.hpp"

using unit::Recorder;

namespace {

    /**
     * The result of parsing a text with a Recorder.
     */
    struct Run {
        bool ok;             ///< what parse() returned
        std::string text;    ///< the diagnostics
        std::size_t errors;  ///< how many errors were reported
        std::vector<std::string> calls;
        std::string trace;  ///< the calls, separated by spaces
        Recorder actions;
    };

    void parse(const std::string &source, Run &run) {
        const std::vector<unit::Token> tokens = unit::scan(source);
        std::ostringstream out;
        octac::utils::DiagnosticReporter reporter("t.oc", source, out, false);
        octac::parser::Parser parser(tokens, reporter, run.actions);
        run.ok = parser.parse();
        run.text = out.str();
        run.errors = reporter.errorCount();
        run.calls = run.actions.calls;
        run.trace = run.actions.text();
    }

    const char *kMain = "function main() -> i32 { return 0; }";

}  // namespace

// ---------------------------------------------------------------- valid programs

TEST(parser_a_valid_program_is_accepted_without_diagnostics) {
    Run run;
    parse(kMain, run);
    CHECK(run.ok);
    CHECK_EQ(run.text, "");
}

TEST(parser_the_parameters_and_the_body_share_one_scope) {
    Run run;
    parse("function f(i32 a) -> i32 { i32 b = a; return b; }", run);
    CHECK_EQ(run.actions.count("enterScope"), 1u);
    CHECK_EQ(run.actions.count("exitScope"), 1u);
}

TEST(parser_calls_the_actions_of_a_function_in_order) {
    Run run;
    parse(kMain, run);
    CHECK_EQ(run.trace, "beginFunction enterScope makeScalar(i32) defineFunction(main) literal(0) "
                        "returnStatement exitScope endFunction(main,2) endProgram");
}

TEST(parser_a_function_is_defined_before_its_body_is_read) {
    Run run;
    parse("function f(i32 a) -> i32 { return a; }", run);
    CHECK(run.ok);
    CHECK_EQ(run.trace,
             "beginFunction enterScope makeScalar(i32) declareParameter(a) makeScalar(i32) "
             "defineFunction(f) use(a) returnStatement exitScope endFunction(f,2) endProgram");
}

TEST(parser_reads_each_parameter_with_its_type) {
    Run run;
    parse("function f(i32 a, vector<f32, 3> b, matrix<f64> c, string s) -> i32 { return 0; }", run);
    CHECK(run.ok);
    CHECK_EQ(run.actions.count("declareParameter"), 4u);
    CHECK_EQ(run.actions.count("makeVector"), 1u);
    CHECK_EQ(run.actions.count("makeMatrix"), 1u);
    CHECK_EQ(run.actions.count("makeString"), 1u);
}

TEST(parser_an_empty_program_is_accepted_after_the_first_function_is_required) {
    Run run;
    parse("", run);
    CHECK(!run.ok);
    CHECK_CONTAINS(run.text, "error: expected 'function' but found end of input");
}

TEST(parser_reads_several_functions) {
    Run run;
    parse("function a() -> i32 { return 0; } function b() -> i32 { return 1; }", run);
    CHECK(run.ok);
    CHECK_EQ(run.actions.count("beginFunction"), 2u);
    CHECK_EQ(run.actions.count("endFunction"), 2u);
    CHECK_EQ(run.actions.count("endProgram"), 1u);
}

// ---------------------------------------------------------------- expressions

TEST(parser_multiplication_binds_tighter_than_addition) {
    Run run;
    parse("function main() -> i32 { i32 x = 1 + 2 * 3; return 0; }", run);
    CHECK_CONTAINS(run.trace,
                   "literal(1) literal(2) literal(3) arithmetic(*) arithmetic(+) initialize(x)");
}

TEST(parser_subtraction_is_left_associative) {
    Run run;
    parse("function main() -> i32 { i32 x = 1 - 2 - 3; return 0; }", run);
    CHECK_CONTAINS(run.trace, "literal(1) literal(2) arithmetic(-) literal(3) arithmetic(-)");
}

TEST(parser_parentheses_change_the_order) {
    Run run;
    parse("function main() -> i32 { i32 x = (1 + 2) * 3; return 0; }", run);
    CHECK_CONTAINS(run.trace, "literal(1) literal(2) arithmetic(+) group literal(3) arithmetic(*)");
}

TEST(parser_and_binds_tighter_than_or) {
    Run run;
    parse("function main() -> i32 { bool x = a or b and c; return 0; }", run);
    CHECK_CONTAINS(
        run.trace,
        "use(a) beginLogical(or) use(b) beginLogical(and) use(c) logical(and) logical(or)");
}

TEST(parser_not_applies_to_a_comparison) {
    Run run;
    parse("function main() -> i32 { bool x = not a < b; return 0; }", run);
    CHECK_CONTAINS(run.trace, "use(a) use(b) comparison(<) logicalNot");
}

TEST(parser_is_not_is_one_comparison) {
    Run run;
    parse("function main() -> i32 { bool x = a is not b; return 0; }", run);
    CHECK_CONTAINS(run.trace, "use(a) use(b) comparison(not is)");
}

TEST(parser_a_sign_applies_to_its_operand) {
    Run run;
    parse("function main() -> i32 { i32 x = - - 1; return 0; }", run);
    CHECK_CONTAINS(run.trace, "literal(1) sign(-) sign(-)");
}

TEST(parser_subscripts_and_transposes_chain_left_to_right) {
    Run run;
    parse("function main() -> i32 { i32 x = m'[1][2]; return 0; }", run);
    CHECK_CONTAINS(run.trace, "use(m) transpose literal(1) subscript literal(2) subscript");
}

TEST(parser_calls_with_arguments) {
    Run run;
    parse("function main() -> i32 { i32 x = f(1, g(2), 3); return 0; }", run);
    CHECK_CONTAINS(run.trace, "literal(1) literal(2) call(g,1) literal(3) call(f,3)");
}

TEST(parser_array_literals_count_their_elements) {
    Run run;
    parse("function main() -> i32 { matrix<i32> m = [[1, 2], [3, 4]]; return 0; }", run);
    CHECK_EQ(run.actions.count("arrayLiteral"), 3u);
    CHECK_CONTAINS(run.trace, "literal(1) literal(2) arrayLiteral(2) literal(3) literal(4) "
                              "arrayLiteral(2) arrayLiteral(2) initialize(m)");
}

// ---------------------------------------------------------------- statements

TEST(parser_assignment_forms) {
    Run run;
    parse("function main() -> i32 { x = 1; x += 2; v[0] = 3; m[0][1] -= 4; return 0; }", run);
    CHECK(run.ok);
    CHECK_CONTAINS(run.trace, "assign(x=)");
    CHECK_CONTAINS(run.trace, "assign(x+=)");
    CHECK_EQ(run.actions.count("assign"), 4u);
    CHECK_EQ(run.actions.count("subscript"), 3u);
}

TEST(parser_a_call_statement) {
    Run run;
    parse("function main() -> i32 { f(1); return 0; }", run);
    CHECK_CONTAINS(run.trace, "literal(1) call(f,1) literal(0) returnStatement");
}

TEST(parser_if_elseif_else_checks_every_condition) {
    Run run;
    parse("function main() -> i32 { if (a) { } elseif (b) { } elseif (c) { } else { } return 0; }",
          run);
    CHECK(run.ok);
    CHECK_EQ(run.actions.count("beginIf"), 1u);
    CHECK_EQ(run.actions.count("ifCondition"), 3u);
    CHECK_EQ(run.actions.count("endBranch"), 3u);
    CHECK_EQ(run.actions.count("endIf"), 1u);
    CHECK_CONTAINS(run.trace, "ifCondition(if)");
    CHECK_CONTAINS(run.trace, "ifCondition(elseif)");
}

TEST(parser_each_block_has_its_own_scope) {
    Run run;
    parse("function main() -> i32 { if (a) { } else { } return 0; }", run);
    // the function scope, and one for each of the two blocks
    CHECK_EQ(run.actions.count("enterScope"), 3u);
    CHECK_EQ(run.actions.count("exitScope"), 3u);
}

TEST(parser_until_and_do_until_enter_a_loop) {
    Run run;
    parse("function main() -> i32 { until (a) { } do { } until (b); return 0; }", run);
    CHECK(run.ok);
    CHECK_EQ(run.actions.count("enterLoop"), 2u);
    CHECK_EQ(run.actions.count("exitLoop"), 2u);
    CHECK_EQ(run.actions.count("untilCondition"), 1u);
    CHECK_EQ(run.actions.count("doCondition"), 1u);
    CHECK_EQ(run.actions.count("endLoop"), 1u);
    CHECK_EQ(run.actions.count("endDoBody"), 1u);
}

TEST(parser_for_over_bounds) {
    Run run;
    parse("function main() -> i32 { for (i32 i = 1 ... 5) { } return 0; }", run);
    CHECK(run.ok);
    CHECK_CONTAINS(
        run.trace,
        "enterLoop literal(1) literal(5) forBounds(i) declareLoopVariable(i) endLoop exitLoop");
}

TEST(parser_for_over_elements) {
    Run run;
    parse("function main() -> i32 { for (f32 x in v) { } return 0; }", run);
    CHECK(run.ok);
    CHECK_CONTAINS(run.trace,
                   "enterLoop use(v) forElements(x) declareLoopVariable(x) endLoop exitLoop");
}

TEST(parser_the_loop_variable_and_the_body_share_one_scope) {
    Run run;
    parse("function main() -> i32 { for (i32 i = 1 ... 5) { } return 0; }", run);
    // the function scope, and one for the loop
    CHECK_EQ(run.actions.count("enterScope"), 2u);
}

TEST(parser_caseof_with_labels_and_default) {
    Run run;
    parse("function main() -> i32 { caseof (x) { case 1: break; case -2: break; default: break; } "
          "return 0; }",
          run);
    CHECK(run.ok);
    CHECK_CONTAINS(run.trace, "caseSubject enterCaseof");
    CHECK_CONTAINS(run.trace, "caseLabel(1)");
    CHECK_CONTAINS(run.trace, "caseLabel(-2)");
    CHECK_EQ(run.actions.count("enterCaseof"), 1u);
    CHECK_EQ(run.actions.count("exitCaseof"), 1u);
    CHECK_EQ(run.actions.count("breakStatement"), 3u);
}

TEST(parser_a_caseof_without_default_is_accepted) {
    Run run;
    parse("function main() -> i32 { caseof (x) { case 1: } return 0; }", run);
    CHECK(run.ok);
}

// ---------------------------------------------------------------- outcomes

namespace {

    /**
     * Parses a function body and returns the outcomes that endFunction received.
     */
    unsigned outcomesOf(const std::string &body) {
        Run run;
        parse("function f() -> i32 { " + body + " }", run);
        for (const std::string &call : run.calls) {
            if (call.compare(0, 12, "endFunction(") == 0) {
                return static_cast<unsigned>(std::stoul(call.substr(call.find(',') + 1)));
            }
        }
        return 0;
    }

}  // namespace

TEST(parser_an_empty_body_goes_on) {
    CHECK_EQ(outcomesOf(""), octac::semantic::Next);
}

TEST(parser_a_return_leaves_the_function) {
    CHECK_EQ(outcomesOf("return 0;"), octac::semantic::Returns);
}

TEST(parser_an_if_without_else_can_go_on) {
    CHECK_EQ(outcomesOf("if (a) { return 0; }"), octac::semantic::Next | octac::semantic::Returns);
}

TEST(parser_an_if_with_else_that_both_return_leaves_the_function) {
    CHECK_EQ(outcomesOf("if (a) { return 0; } else { return 1; }"), octac::semantic::Returns);
}

TEST(parser_an_elseif_chain_is_combined) {
    CHECK_EQ(outcomesOf("if (a) { return 0; } elseif (b) { return 1; } else { return 2; }"),
             octac::semantic::Returns);
    CHECK_EQ(outcomesOf("if (a) { return 0; } elseif (b) { }"),
             octac::semantic::Next | octac::semantic::Returns);
}

TEST(parser_a_loop_that_tests_first_can_be_skipped) {
    CHECK_EQ(outcomesOf("until (a) { return 0; }"),
             octac::semantic::Next | octac::semantic::Returns);
}

TEST(parser_a_loop_that_tests_last_that_returns_leaves_the_function) {
    CHECK_EQ(outcomesOf("do { return 0; } until (a);"), octac::semantic::Returns);
}

TEST(parser_a_break_ends_the_loop_not_the_function) {
    CHECK_EQ(outcomesOf("until (a) { break; }"), octac::semantic::Next);
}

TEST(parser_a_statement_after_a_return_is_unreachable_once_per_stretch) {
    Run run;
    parse("function f() -> i32 { return 0; x = 1; y = 2; }", run);
    CHECK_EQ(run.actions.count("unreachable"), 1u);
}

TEST(parser_a_statement_after_a_return_in_a_branch_is_reachable) {
    Run run;
    parse("function f() -> i32 { if (a) { return 0; } x = 1; return 1; }", run);
    CHECK_EQ(run.actions.count("unreachable"), 0u);
}

// ---------------------------------------------------------------- syntax errors

TEST(parser_a_missing_expression_is_reported) {
    Run run;
    parse("function main() -> i32 { i32 x = ; return 0; }", run);
    CHECK(!run.ok);
    CHECK_EQ(run.errors, 1u);
    CHECK_CONTAINS(run.text, "t.oc:1:34: error: expected an expression but found ';'");
}

TEST(parser_tells_the_actions_about_a_syntax_error) {
    Run run;
    parse("function main() -> i32 { i32 x = ; return 0; }", run);
    CHECK_EQ(run.actions.count("syntaxError"), 1u);
}

TEST(parser_goes_on_with_the_next_statement_after_an_error) {
    Run run;
    parse("function main() -> i32 { i32 x = ; i32 y = 1; return 0; }", run);
    CHECK(!run.ok);
    CHECK_EQ(run.actions.count("initialize"), 1u);
    CHECK_CONTAINS(run.trace, "initialize(y)");
    CHECK_EQ(run.actions.count("returnStatement"), 1u);
}

TEST(parser_reports_an_error_in_each_of_two_statements) {
    Run run;
    parse("function main() -> i32 { i32 x = ; i32 y = ; return 0; }", run);
    CHECK_EQ(run.errors, 2u);
}

TEST(parser_goes_on_with_the_next_function_after_an_error_in_a_header) {
    Run run;
    parse("function f( -> i32 { } function g() -> i32 { return 0; }", run);
    CHECK(!run.ok);
    CHECK_CONTAINS(run.trace, "defineFunction(g)");
    CHECK_EQ(run.actions.count("endProgram"), 1u);
}

TEST(parser_skips_text_between_functions) {
    Run run;
    parse("function f() -> i32 { return 0; } 1 2 3 function g() -> i32 { return 0; }", run);
    CHECK(!run.ok);
    CHECK_EQ(run.errors, 1u);
    CHECK_EQ(run.actions.count("defineFunction"), 2u);
}

TEST(parser_a_missing_brace_is_reported_at_the_end_of_input) {
    Run run;
    parse("function main() -> i32 { return 0;", run);
    CHECK(!run.ok);
    CHECK_CONTAINS(run.text, "error: expected '}' but found end of input");
}

TEST(parser_an_error_inside_a_nested_block_leaves_the_outer_block_intact) {
    Run run;
    parse("function main() -> i32 { if (a) { i32 x = ; } return 0; }", run);
    CHECK_EQ(run.errors, 1u);
    CHECK_EQ(run.actions.count("returnStatement"), 1u);
}

TEST(parser_two_errors_at_the_same_token_are_reported_once) {
    Run run;
    parse("function main() -> i32 { i32 x = ) ; return 0; }", run);
    CHECK_EQ(run.errors, 1u);
}

TEST(parser_scopes_and_loops_are_closed_after_errors) {
    Run run;
    parse("function f() -> i32 { until (a) { for (i32 i = 1 ... ) { } } caseof (x) { case : } }",
          run);
    CHECK(!run.ok);
    CHECK_EQ(run.actions.count("enterScope"), run.actions.count("exitScope"));
    CHECK_EQ(run.actions.count("enterLoop"), run.actions.count("exitLoop"));
    CHECK_EQ(run.actions.count("enterCaseof"), run.actions.count("exitCaseof"));
}

TEST(parser_a_token_that_cannot_start_a_function_is_reported) {
    Run run;
    parse("i32 x;", run);
    CHECK(!run.ok);
    CHECK_CONTAINS(run.text, "error: expected 'function' but found 'i32'");
}

TEST(parser_deeply_nested_expressions_are_rejected) {
    std::string source = "function main() -> i32 { i32 x = ";
    source += std::string(1500, '(') + "1" + std::string(1500, ')');
    source += "; return 0; }";
    Run run;
    parse(source, run);
    CHECK(!run.ok);
    CHECK_CONTAINS(run.text, "error: nesting is too deep (more than 1000 levels)");
    CHECK_EQ(run.actions.count("enterScope"), run.actions.count("exitScope"));
}

TEST(parser_deeply_nested_blocks_are_rejected) {
    std::string source = "function main() -> i32 { ";
    for (int i = 0; i < 1500; ++i) {
        source += "if (a) { ";
    }
    for (int i = 0; i < 1500; ++i) {
        source += "} ";
    }
    source += "}";
    Run run;
    parse(source, run);
    CHECK(!run.ok);
    CHECK_CONTAINS(run.text, "nesting is too deep");
    CHECK_EQ(run.actions.count("enterScope"), run.actions.count("exitScope"));
}

TEST(parser_a_long_program_is_accepted) {
    std::string source;
    for (int i = 0; i < 2000; ++i) {
        source += "function fn" + std::to_string(i) + "() -> i32 { return 0; }\n";
    }
    Run run;
    parse(source, run);
    CHECK(run.ok);
    CHECK_EQ(run.actions.count("endFunction"), 2000u);
}
