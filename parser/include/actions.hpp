#pragma once

#include <cstddef>
#include <vector>

#include "outcomes.hpp"
#include "symbol_table.hpp"
#include "token.hpp"
#include "type.hpp"
#include "value.hpp"

namespace octac::semantic {

    /**
     * @brief The action symbols the parser runs while it reads a program.
     *
     * The parser calls one function here at each point of a production where the translation
     * scheme has an action symbol. Inherited attributes arrive as parameters and synthesized
     * attributes leave as return values. An expression is described by its Value: its type, with
     * the constant value when it is known, and where it is in the IR.
     */
    class Actions {
    public:
        virtual ~Actions() = default;

        /**
         * @brief Starts a function: nothing of the previous function applies any more.
         */
        virtual void beginFunction() = 0;

        /**
         * @brief Records a function once its header has been read, before its body.
         *
         * The function is defined before the body so that it can call itself. A vector or
         * matrix return type must have its sizes written.
         *
         * @param name The identifier of the function.
         * @param params The type of each parameter, in order.
         * @param result The return type.
         */
        virtual void defineFunction(const lexer::Token &name, const std::vector<Type> &params,
                                    const Type &result) = 0;

        /**
         * @brief Ends a function once its body has been read.
         *
         * @param name The identifier of the function.
         * @param closing The `}` that ends the body.
         * @param body How control can leave the body.
         */
        virtual void endFunction(const lexer::Token &name, const lexer::Token &closing,
                                 Outcomes body) = 0;

        /**
         * @brief Ends the program: the checks that need every function.
         */
        virtual void endProgram() = 0;

        /**
         * @brief Tells that the parser reported a syntax error.
         */
        virtual void syntaxError() = 0;

        /**
         * @brief Opens a scope.
         */
        virtual void enterScope() = 0;

        /**
         * @brief Closes the innermost scope.
         */
        virtual void exitScope() = 0;

        /**
         * @brief Enters a loop, whose body `break` and `continue` may leave.
         */
        virtual void enterLoop() = 0;

        /**
         * @brief Leaves a loop.
         */
        virtual void exitLoop() = 0;

        /**
         * @brief Gives the type written as a scalar type name.
         *
         * @param name The SCALAR token.
         * @return The scalar type.
         */
        virtual Type makeScalar(const lexer::Token &name) = 0;

        /**
         * @brief Gives the type `string`.
         *
         * @return The string type.
         */
        virtual Type makeString() = 0;

        /**
         * @brief Gives a vector type, checking its size.
         *
         * @param scalar The SCALAR token of the element type.
         * @param size The INT token of the size, or nullptr when no size is written.
         * @return The vector type, or the error type when the size is not valid.
         */
        virtual Type makeVector(const lexer::Token &scalar, const lexer::Token *size) = 0;

        /**
         * @brief Gives a matrix type, checking its sizes.
         *
         * @param scalar The SCALAR token of the element type.
         * @param rows The INT token of the rows, or nullptr when no sizes are written.
         * @param cols The INT token of the columns, or nullptr when no sizes are written.
         * @return The matrix type, or the error type when a size is not valid.
         */
        virtual Type makeMatrix(const lexer::Token &scalar, const lexer::Token *rows,
                                const lexer::Token *cols) = 0;

        /**
         * @brief Declares a parameter in the scope of the function.
         *
         * A vector or matrix parameter must have its sizes written, because nothing else
         * gives them at compile time.
         *
         * @param type The type of the parameter.
         * @param name The identifier of the parameter.
         * @return The type the parameter has for the callers: @p type, or the error type when
         *         a size is missing.
         */
        virtual Type declareParameter(const Type &type, const lexer::Token &name) = 0;

        /**
         * @brief Declares a variable with its initial value.
         *
         * The value is checked before the name is declared, so it cannot see the name. A size
         * that is not written in the declared type is the size of the value.
         *
         * @param declared The declared type.
         * @param name The identifier of the variable.
         * @param op The assignment operator that follows the identifier.
         * @param value The initial value.
         */
        virtual void initialize(const Type &declared, const lexer::Token &name,
                                const lexer::Token &op, const Value &value) = 0;

        /**
         * @brief Checks the bounds of a counting `for` loop.
         *
         * @param declared The declared type of the loop variable.
         * @param name The identifier of the loop variable.
         * @param op The assignment operator after the identifier.
         * @param first The first bound.
         * @param ellipsis The `...` token.
         * @param last The last bound.
         * @return The type of the loop variable.
         */
        virtual Type forBounds(const Type &declared, const lexer::Token &name,
                               const lexer::Token &op, const Value &first,
                               const lexer::Token &ellipsis, const Value &last) = 0;

        /**
         * @brief Checks the collection of a `for ... in` loop.
         *
         * @param declared The declared type of the loop variable.
         * @param name The identifier of the loop variable.
         * @param in The `in` token.
         * @param collection The collection.
         * @return The type of the loop variable.
         */
        virtual Type forElements(const Type &declared, const lexer::Token &name,
                                 const lexer::Token &in, const Value &collection) = 0;

        /**
         * @brief Declares the variable of a `for` loop and starts the loop.
         *
         * The bounds or the collection of the loop were given to forBounds or forElements.
         *
         * @param type The type of the loop variable.
         * @param name The identifier of the loop variable.
         */
        virtual void declareLoopVariable(const Type &type, const lexer::Token &name) = 0;

        /**
         * @brief Warns about the first statement of a stretch of code that cannot run.
         *
         * @param first The first token of the statement.
         */
        virtual void unreachable(const lexer::Token &first) = 0;

        /**
         * @brief Starts an `if` statement.
         */
        virtual void beginIf() = 0;

        /**
         * @brief Checks the condition of an `if` or an `elseif` and starts its branch.
         *
         * @param condition The condition.
         * @param keyword The `if` or `elseif` keyword.
         */
        virtual void ifCondition(const Value &condition, const lexer::Token &keyword) = 0;

        /**
         * @brief Ends the branch of an `if` or an `elseif`.
         */
        virtual void endBranch() = 0;

        /**
         * @brief Ends an `if` statement, after its last branch and its `else` block.
         */
        virtual void endIf() = 0;

        /**
         * @brief Starts an `until` loop, before its condition.
         */
        virtual void beginUntil() = 0;

        /**
         * @brief Checks the condition of an `until` loop and starts its body.
         *
         * @param condition The condition.
         * @param keyword The `until` keyword.
         */
        virtual void untilCondition(const Value &condition, const lexer::Token &keyword) = 0;

        /**
         * @brief Starts a `do ... until` loop, before its body.
         */
        virtual void beginDo() = 0;

        /**
         * @brief Ends the body of a `do ... until` loop, before its condition.
         */
        virtual void endDoBody() = 0;

        /**
         * @brief Checks the condition of a `do ... until` loop and ends the loop.
         *
         * @param condition The condition.
         * @param keyword The `until` keyword.
         */
        virtual void doCondition(const Value &condition, const lexer::Token &keyword) = 0;

        /**
         * @brief Ends a loop whose body has been read: an `until` or a `for` loop.
         */
        virtual void endLoop() = 0;

        /**
         * @brief Checks the value of a `caseof`.
         *
         * @param value The value.
         * @param keyword The `caseof` keyword.
         * @return The value the labels are compared with, or the error type.
         */
        virtual Value caseSubject(const Value &value, const lexer::Token &keyword) = 0;

        /**
         * @brief Enters the arms of a `caseof`.
         *
         * @param subject The result of caseSubject.
         */
        virtual void enterCaseof(const Value &subject) = 0;

        /**
         * @brief Ends the statements of a `case` arm.
         */
        virtual void endCase() = 0;

        /**
         * @brief Leaves a `caseof`.
         */
        virtual void exitCaseof() = 0;

        /**
         * @brief Checks the label of a `case` arm of the innermost `caseof`.
         *
         * @param first The first token of the label: a sign or the literal.
         * @param number The number after the sign, or nullptr when there is no sign.
         */
        virtual void caseLabel(const lexer::Token &first, const lexer::Token *number) = 0;

        /**
         * @brief Checks a `return` statement.
         *
         * @param value The returned expression.
         * @param keyword The `return` keyword.
         */
        virtual void returnStatement(const Value &value, const lexer::Token &keyword) = 0;

        /**
         * @brief Checks a `break` statement.
         *
         * @param keyword The `break` keyword.
         * @return Breaks, or Next when the statement is not inside a loop or caseof.
         */
        virtual Outcomes breakStatement(const lexer::Token &keyword) = 0;

        /**
         * @brief Checks a `continue` statement.
         *
         * @param keyword The `continue` keyword.
         * @return Continues, or Next when the statement is not inside a loop.
         */
        virtual Outcomes continueStatement(const lexer::Token &keyword) = 0;

        /**
         * @brief Checks an assignment to a variable or an element.
         *
         * @param target The variable or the element.
         * @param name The identifier of the variable.
         * @param op The assignment operator.
         * @param value The assigned expression.
         */
        virtual void assign(const Value &target, const lexer::Token &name, const lexer::Token &op,
                            const Value &value) = 0;

        /**
         * @brief Gives the value of a literal.
         *
         * @param token The literal.
         * @return The value, with its constant.
         */
        virtual Value literal(const lexer::Token &token) = 0;

        /**
         * @brief Gives the value of a variable that is used.
         *
         * @param name The identifier.
         * @return The variable, or the error type.
         */
        virtual Value use(const lexer::Token &name) = 0;

        /**
         * @brief Checks a call.
         *
         * @param name The identifier of the function.
         * @param arguments The arguments, in order.
         * @return The result of the function, or the error type.
         */
        virtual Value call(const lexer::Token &name, const std::vector<Value> &arguments) = 0;

        /**
         * @brief Gives an element of a vector or a row of a matrix.
         *
         * @param array The value that is indexed.
         * @param index The index.
         * @param bracket The `[` token.
         * @return The element, or the error type.
         */
        virtual Value subscript(const Value &array, const Value &index,
                                const lexer::Token &bracket) = 0;

        /**
         * @brief Gives a transposed matrix.
         *
         * @param operand The value that is transposed.
         * @param op The transpose token.
         * @return The transposed value, or the error type.
         */
        virtual Value transpose(const Value &operand, const lexer::Token &op) = 0;

        /**
         * @brief Gives an array literal.
         *
         * @param bracket The `[` token.
         * @param elements The elements, in order.
         * @return The vector or matrix, or the error type.
         */
        virtual Value arrayLiteral(const lexer::Token &bracket,
                                   const std::vector<Value> &elements) = 0;

        /**
         * @brief Marks an expression that was written in parentheses.
         *
         * @param value The expression.
         * @return The same value, marked.
         */
        virtual Value group(const Value &value) = 0;

        /**
         * @brief Starts the right operand of `and` and `or`, which runs only when needed.
         *
         * @param left The left operand.
         * @param op The operator token.
         */
        virtual void beginLogical(const Value &left, const lexer::Token &op) = 0;

        /**
         * @brief Gives `left or right` and `left and right`, after beginLogical.
         *
         * @param left The left operand.
         * @param right The right operand.
         * @param op The operator token.
         * @return bool, or the error type.
         */
        virtual Value logical(const Value &left, const Value &right, const lexer::Token &op) = 0;

        /**
         * @brief Gives `not operand`.
         *
         * @param operand The operand.
         * @param op The `not` token.
         * @return bool, or the error type.
         */
        virtual Value logicalNot(const Value &operand, const lexer::Token &op) = 0;

        /**
         * @brief Gives a comparison.
         *
         * @param left The left operand.
         * @param right The right operand.
         * @param op The operator token.
         * @param negated Whether the operator is `is not`.
         * @return bool, or the error type.
         */
        virtual Value comparison(const Value &left, const Value &right, const lexer::Token &op,
                                 bool negated) = 0;

        /**
         * @brief Gives a binary arithmetic operation.
         *
         * @param left The left operand.
         * @param right The right operand.
         * @param op The operator token.
         * @return The result, with the constant when both operands are constants.
         */
        virtual Value arithmetic(const Value &left, const Value &right, const lexer::Token &op) = 0;

        /**
         * @brief Gives a unary plus or minus.
         *
         * @param operand The operand.
         * @param op The sign token.
         * @return The result, or the error type.
         */
        virtual Value sign(const Value &operand, const lexer::Token &op) = 0;
    };

}  // namespace octac::semantic
