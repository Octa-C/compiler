#include "fixture.hpp"
#include "symbol_table.hpp"

using namespace octac::semantic;

namespace {

    Symbol symbol(const std::string &name, std::size_t level, Scalar scalar = Scalar::I32) {
        return Symbol{name, SymbolKind::Variable, unit::scalarOf(scalar), level, 1, 1};
    }

}  // namespace

TEST(symbols_start_in_no_scope) {
    SymbolTable table;
    CHECK(table.lookup("x") == nullptr);
}

TEST(symbols_a_declared_name_is_found) {
    SymbolTable table;
    table.enterScope();
    table.declare(symbol("x", table.level()));
    const Symbol *found = table.lookup("x");
    CHECK(found != nullptr);
    CHECK(found->type.scalar == Scalar::I32);
    CHECK(table.lookup("y") == nullptr);
}

TEST(symbols_the_function_scope_is_level_zero) {
    SymbolTable table;
    table.enterScope();
    CHECK_EQ(table.level(), 0u);
    table.enterScope();
    CHECK_EQ(table.level(), 1u);
    table.exitScope();
    CHECK_EQ(table.level(), 0u);
}

TEST(symbols_an_inner_scope_sees_the_outer_names) {
    SymbolTable table;
    table.enterScope();
    table.declare(symbol("x", 0));
    table.enterScope();
    CHECK(table.lookup("x") != nullptr);
    CHECK(table.lookupCurrent("x") == nullptr);
}

TEST(symbols_an_inner_name_hides_the_outer_one) {
    SymbolTable table;
    table.enterScope();
    table.declare(symbol("x", 0, Scalar::I32));
    table.enterScope();
    table.declare(symbol("x", 1, Scalar::F64));
    CHECK(table.lookup("x")->type.scalar == Scalar::F64);
    table.exitScope();
    CHECK(table.lookup("x")->type.scalar == Scalar::I32);
}

TEST(symbols_names_leave_with_their_scope) {
    SymbolTable table;
    table.enterScope();
    table.enterScope();
    table.declare(symbol("inner", 1));
    table.exitScope();
    CHECK(table.lookup("inner") == nullptr);
}

TEST(symbols_lookup_current_finds_only_the_innermost_scope) {
    SymbolTable table;
    table.enterScope();
    table.declare(symbol("x", 0));
    CHECK(table.lookupCurrent("x") != nullptr);
    table.enterScope();
    CHECK(table.lookupCurrent("x") == nullptr);
}
