#include "fixture.hpp"
#include "outcomes.hpp"

using namespace octac::semantic;

TEST(outcomes_a_statement_after_one_that_goes_on_adds_its_outcomes) {
    CHECK_EQ(sequence(Next, Returns), Returns);
    CHECK_EQ(sequence(Next, Next | Breaks), Next | Breaks);
}

TEST(outcomes_a_statement_after_a_return_is_not_reached) {
    CHECK_EQ(sequence(Returns, Next), Returns);
    CHECK_EQ(sequence(Breaks, Returns), Breaks);
}

TEST(outcomes_a_branch_that_goes_on_keeps_the_earlier_exits) {
    CHECK_EQ(sequence(Next | Breaks, Returns), Breaks | Returns);
    CHECK_EQ(sequence(Next | Returns, Next), Returns | Next);
}

TEST(outcomes_a_loop_that_tests_first_can_be_skipped) {
    CHECK_EQ(testedFirst(Returns), Next | Returns);
    CHECK_EQ(testedFirst(Breaks), Next);
    CHECK_EQ(testedFirst(Next | Continues), Next);
}

TEST(outcomes_a_loop_that_tests_last_runs_once) {
    CHECK_EQ(testedLast(Returns), Returns);
    CHECK_EQ(testedLast(Next), Next);
    CHECK_EQ(testedLast(Breaks), Next);
    CHECK_EQ(testedLast(Continues), Next);
    CHECK_EQ(testedLast(Breaks | Returns), Next | Returns);
}

TEST(outcomes_a_break_leaves_a_caseof_arm) {
    CHECK_EQ(leaveArm(Breaks), Next);
    CHECK_EQ(leaveArm(Breaks | Returns), Next | Returns);
    CHECK_EQ(leaveArm(Continues), Continues);
    CHECK_EQ(leaveArm(Returns), Returns);
}
