#pragma once

#include "diagnostics.hpp"
#include "parse_tree.hpp"
#include "symbol_table.hpp"
#include "token.hpp"
#include "type.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace octac::semantic {

    /**
     * @brief The ways control can leave a statement, as a set of bits.
     *
     * A statement can fall through to the next one (Next), return from the function (Returns),
     * leave the loop or caseof around it (Breaks), or go to the next iteration (Continues).
     */
    using Outcomes = unsigned;
    inline constexpr Outcomes Next = 1U;       ///< control goes on to the next statement
    inline constexpr Outcomes Returns = 2U;    ///< a return leaves the function
    inline constexpr Outcomes Breaks = 4U;     ///< a break leaves the loop or caseof
    inline constexpr Outcomes Continues = 8U;  ///< a continue goes to the next iteration

    /**
     * @brief The semantic analyzer: a second pass over the parse tree.
     *
     * There is one private function per nonterminal it needs, in the same order as the parser.
     * The tree is walked from left to right, so a name is visible only after its declaration.
     *
     * A semantic error is reported to the DiagnosticReporter and checking carries on, so one run
     * finds many errors.
     */
    class Checker {
    public:
        /**
         * @brief Creates a checker.
         *
         * @param diagnostics Receives one diagnostic for every semantic error and warning.
         */
        explicit Checker(utils::DiagnosticReporter &diagnostics);

        /**
         * @brief Checks a whole program.
         *
         * @param program The Program node returned by Parser::parse.
         */
        void check(const parser::ParseNode &program);

    private:
        utils::DiagnosticReporter &reporter;  ///< receives semantic errors and warnings
        SymbolTable symbols;                  ///< the names visible at the current node
        std::unordered_map<std::string, Function> functions;  ///< functions defined so far
        lexer::Token end{};   ///< the closing brace of the last function, for a missing main
        std::string current;  ///< the name of the function being checked
        Type returnType;      ///< the return type of the function being checked
        int loops = 0;        ///< how many loops enclose the current statement
        int caseofs = 0;      ///< how many caseofs enclose the current statement

        /**
         * @brief Reports an error and underlines the token where it is.
         *
         * @param at The token to underline.
         * @param message What is wrong.
         */
        void error(const lexer::Token &at, const std::string &message);

        /**
         * @brief Reports a warning and underlines the token where it is.
         *
         * @param at The token to underline.
         * @param message What may be wrong.
         */
        void warning(const lexer::Token &at, const std::string &message);

        /**
         * @brief Checks one function and the functions after it.
         *
         * A function other than `main` whose body can reach its closing brace gets a warning:
         * it returns the zero value of its return type there.
         *
         * @param node A Program or ProgramP node. An empty ProgramP ends the program.
         */
        void function(const parser::ParseNode &node);

        /**
         * @brief Declares the parameters of a function in the scope of its body.
         *
         * @param node A Params node.
         * @return The type of each parameter, in order.
         */
        std::vector<Type> params(const parser::ParseNode &node);

        /**
         * @brief Records a function so that later code can call it.
         *
         * Reports a second function with the same name, and a `main` that does not take no
         * parameters and return i32.
         *
         * @param name The function name.
         * @param signature Its parameter types and return type.
         */
        void define(const lexer::Token &name, const Function &signature);

        /**
         * @brief Reads a written type.
         *
         * @param node A Type node.
         * @return The type it spells.
         */
        Type type(const parser::ParseNode &node);

        /**
         * @brief Reads the size written in a vector or matrix type.
         *
         * Reports a size of 0 and a size too large to be stored.
         *
         * @param node A leaf holding an INT token.
         * @return The size, or std::nullopt after an error.
         */
        std::optional<std::size_t> dimension(const parser::ParseNode &node);

        /**
         * @brief Declares a variable or parameter in the innermost scope.
         *
         * Reports an error when the innermost scope already declares the name.
         *
         * @param declared The declared type.
         * @param name The identifier token being declared.
         * @param kind Whether it is a variable or a parameter.
         */
        void declare(const Type &declared, const lexer::Token &name, SymbolKind kind);

        /**
         * @brief Checks that a used name has been declared.
         *
         * Variables and functions share one namespace, so a function name used as a value gets
         * its own message.
         *
         * @param name The identifier token being used.
         * @return The declared type, or the Error type for an undeclared name.
         */
        Type use(const lexer::Token &name);

        /**
         * @brief Checks that a value can be stored in a place of another type.
         *
         * Widening is silent. A constant is checked by its value: a warning when it does not fit
         * the type. Narrowing a value that is not constant is a warning. A different shape, and
         * a conversion between bool and a number, is an error.
         *
         * @param from The type of the value.
         * @param to The type of the place it is stored in.
         * @param where The token where a diagnostic is reported.
         * @param context The end of the message, such as " in initialization of 'x'".
         */
        void convert(const Type &from, const Type &to, const lexer::Token &where,
                     const std::string &context);

        /**
         * @brief Checks an assignment `x = e`, or a compound one such as `x += e`.
         *
         * A compound assignment `x op= e` is checked as `x = x op e`.
         *
         * @param target The type of the place assigned to.
         * @param name The variable assigned to.
         * @param op The ASSIGNMENT token.
         * @param value The type of the right-hand side.
         */
        void assign(const Type &target, const lexer::Token &name, const lexer::Token &op,
                    const Type &value);

        /**
         * @brief Checks that the condition of an `if`, `elseif` or `until` is a bool.
         *
         * @param type The type of the condition.
         * @param keyword The keyword before the condition, where an error is reported.
         */
        void condition(const Type &type, const lexer::Token &keyword);

        /**
         * @brief Checks a braced block in a new scope.
         *
         * @param node The Stmts node between the braces.
         * @return How control can leave the block.
         */
        Outcomes block(const parser::ParseNode &node);

        /**
         * @brief Checks a statement list in the current scope.
         *
         * Warns once at the first statement that control cannot reach.
         *
         * @param node A Stmts node.
         * @return How control can leave the list. An empty list gives Next.
         */
        Outcomes stmts(const parser::ParseNode &node);

        /**
         * @brief Checks one statement.
         *
         * @param node A Stmt node.
         * @return How control can leave the statement.
         */
        Outcomes stmt(const parser::ParseNode &node);

        /**
         * @brief Checks the rest of a statement that starts with an identifier.
         *
         * @param name The identifier the statement starts with.
         * @param node The StmtP node after it.
         */
        void stmtP(const lexer::Token &name, const parser::ParseNode &node);

        /**
         * @brief Checks the header and body of a `for` loop.
         *
         * The bounds are checked before the loop variable is declared. The loop variable and the
         * body share one scope. A counting loop needs an integer variable and `=`, and a loop
         * with `in` goes over the elements of a vector or the rows of a matrix.
         *
         * @param declared The type of the loop variable.
         * @param name The loop variable.
         * @param node The StmtP3 node after it.
         * @return How control can leave the loop.
         */
        Outcomes forLoop(const Type &declared, const lexer::Token &name,
                         const parser::ParseNode &node);

        /**
         * @brief Checks the `elseif` branches of an `if`.
         *
         * @param node An ElseIfs node.
         * @return How control can leave the branches. No branch gives the empty set.
         */
        Outcomes elseIfs(const parser::ParseNode &node);

        /**
         * @brief Checks the `case` arms of a `caseof`.
         *
         * Each label must be comparable with the value being matched, and no value may appear
         * twice: labels are compared by value after conversion to the type of the subject, so
         * 1 and 1.0 are the same label when the subject is a float.
         *
         * @param node A Cases node.
         * @param subject The type of the value being matched.
         * @return How control can leave the arms. A break that leaves an arm gives Next.
         */
        Outcomes cases(const parser::ParseNode &node, const Type &subject);

        /**
         * @brief Checks an `or` expression.
         *
         * @param node An Expr node.
         * @return The type of the expression.
         */
        Type expr(const parser::ParseNode &node);

        /**
         * @brief Checks an `and` expression.
         *
         * @param node An AndExpr node.
         * @return The type of the expression.
         */
        Type andExpr(const parser::ParseNode &node);

        /**
         * @brief Checks a `not` expression.
         *
         * @param node A NotExpr node.
         * @return The type of the expression.
         */
        Type notExpr(const parser::ParseNode &node);

        /**
         * @brief Checks a comparison.
         *
         * @param node A Comp node.
         * @return The type of the expression.
         */
        Type comp(const parser::ParseNode &node);

        /**
         * @brief Checks a sum or difference.
         *
         * @param node A Sum node.
         * @return The type of the expression.
         */
        Type sum(const parser::ParseNode &node);

        /**
         * @brief Checks a product, quotient or remainder.
         *
         * @param node A Product node.
         * @return The type of the expression.
         */
        Type product(const parser::ParseNode &node);

        /**
         * @brief Checks a unary plus or minus.
         *
         * A minus on a vector or matrix keeps its type. On a scalar it widens i16 to i32.
         *
         * @param node An Operand node.
         * @return The type of the expression.
         */
        Type operand(const parser::ParseNode &node);

        /**
         * @brief Checks the subscripts and transposes after an operand.
         *
         * @param node An IndexedData node.
         * @return The type of the expression.
         */
        Type indexedData(const parser::ParseNode &node);

        /**
         * @brief Checks a name, call, literal, parenthesized expression or array literal.
         *
         * @param node A Data node.
         * @return The type of the expression.
         */
        Type data(const parser::ParseNode &node);

        /**
         * @brief Checks the arguments of a call or the elements of an array literal.
         *
         * @param node An Args node.
         * @return The type of each argument, in order.
         */
        std::vector<Type> args(const parser::ParseNode &node);

        /**
         * @brief Checks a call `f(a, b, ...)`.
         *
         * A function can only be called after its definition, or from its own body. `printf` is
         * built in unless the program defines it: it takes a format string and then any values.
         *
         * @param name The called name.
         * @param arguments The type of each argument.
         * @return The return type of the function, or the Error type.
         */
        Type call(const lexer::Token &name, const std::vector<Type> &arguments);

        /**
         * @brief Checks one subscript `a[i]`.
         *
         * @param array The type of the subscripted value.
         * @param index The type of the index.
         * @param bracket The `[` token, where an error is reported.
         * @return The element type: a scalar for a vector, a row vector for a matrix.
         */
        Type subscript(const Type &array, const Type &index, const lexer::Token &bracket);

        /**
         * @brief Checks an array literal `[a, b, ...]`.
         *
         * Scalars make a vector and vectors make a matrix whose rows they are. The elements must
         * all be numbers or all be bools.
         *
         * @param bracket The `[` token, where an error is reported.
         * @param elements The type of each element.
         * @return The type of the literal, with its values when every element is a constant.
         */
        Type arrayLiteral(const lexer::Token &bracket, const std::vector<Type> &elements);

        /**
         * @brief Gives the type of a literal.
         *
         * @param token An INT, FLOAT, STRING_LIT or BOOL_LIT token.
         * @return Its type and value. An integer literal is i32 when it fits, otherwise i64.
         */
        Type literal(const lexer::Token &token);

        /**
         * @brief Checks the operands of `and` and `or`.
         *
         * Both must be single bools. Vectors and matrices of bools are not allowed.
         *
         * @param left The type of the left operand.
         * @param right The type of the right operand.
         * @param op The operator token, where an error is reported.
         * @return The type of the result.
         */
        Type logical(const Type &left, const Type &right, const lexer::Token &op);

        /**
         * @brief Checks the operands of `<`, `>`, `<=`, `>=`, `is` and `is not`.
         *
         * Two numbers, or two strings, can be compared, and two bools with `is`. Vectors and
         * matrices cannot be compared. The result is always a single bool.
         *
         * @param left The type of the left operand.
         * @param right The type of the right operand.
         * @param op The operator token, where an error is reported.
         * @return The type of the result.
         */
        Type comparison(const Type &left, const Type &right, const lexer::Token &op);

        /**
         * @brief Checks the operands of `+`, `-`, `*`, `/`, `%`, `.*` and `./`.
         *
         * Arithmetic on two scalar constants is done at compile time. Division by a constant 0
         * and a constant result that does not fit the result type are warnings.
         *
         * @param left The type of the left operand.
         * @param right The type of the right operand.
         * @param op The operator token, where an error is reported.
         * @return The type of the result.
         */
        Type arithmetic(const Type &left, const Type &right, const lexer::Token &op);

        /**
         * @brief Reports operands that an operator does not accept.
         *
         * @param left The type of the left operand.
         * @param right The type of the right operand.
         * @param op The operator token.
         * @return The Error type, so that the expression around it reports nothing more.
         */
        Type invalidOperands(const Type &left, const Type &right, const lexer::Token &op);

        /**
         * @brief Reports arrays an operator accepts except that their sizes do not match.
         *
         * @param left The type of the left operand.
         * @param right The type of the right operand.
         * @param op The operator token.
         * @return The Error type, so that the expression around it reports nothing more.
         */
        Type dimensionMismatch(const Type &left, const Type &right, const lexer::Token &op);
    };

}  // namespace octac::semantic
