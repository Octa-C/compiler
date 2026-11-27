#pragma once

#include <cstddef>
#include <vector>

#include "outcomes.hpp"
#include "symbol_table.hpp"
#include "token.hpp"
#include "type.hpp"

namespace octac::semantic {

    /**
     * @brief The action symbols the parser runs while it reads a program.
     *
     * The parser calls one function here at each point of a production where the translation
     * scheme has an action symbol. Inherited attributes arrive as parameters and synthesized
     * attributes leave as return values. An expression is described by its Type, which also
     * carries the constant value when it is known.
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
         * @brief Enters the body of a loop.
         */
        virtual void enterLoop() = 0;

        /**
         * @brief Leaves the body of a loop.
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
         * @param value The type of the initial value.
         */
        virtual void initialize(const Type &declared, const lexer::Token &name,
                                const lexer::Token &op, const Type &value) = 0;

        /**
         * @brief Checks the bounds of a counting `for` loop.
         *
         * @param declared The declared type of the loop variable.
         * @param name The identifier of the loop variable.
         * @param op The assignment operator after the identifier.
         * @param first The type of the first bound.
         * @param ellipsis The `...` token.
         * @param last The type of the last bound.
         * @return The type of the loop variable.
         */
        virtual Type forBounds(const Type &declared, const lexer::Token &name,
                               const lexer::Token &op, const Type &first,
                               const lexer::Token &ellipsis, const Type &last) = 0;

        /**
         * @brief Checks the collection of a `for ... in` loop.
         *
         * @param declared The declared type of the loop variable.
         * @param name The identifier of the loop variable.
         * @param in The `in` token.
         * @param collection The type of the collection.
         * @return The type of the loop variable.
         */
        virtual Type forElements(const Type &declared, const lexer::Token &name,
                                 const lexer::Token &in, const Type &collection) = 0;

        /**
         * @brief Declares the variable of a `for` loop in the scope of the loop.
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
         * @brief Checks that a condition is a bool.
         *
         * @param type The type of the condition.
         * @param keyword The keyword of the statement that has the condition.
         */
        virtual void condition(const Type &type, const lexer::Token &keyword) = 0;

        /**
         * @brief Checks the value of a `caseof`.
         *
         * @param type The type of the value.
         * @param keyword The `caseof` keyword.
         * @return The type the labels are compared with, or the error type.
         */
        virtual Type caseSubject(const Type &type, const lexer::Token &keyword) = 0;

        /**
         * @brief Enters the arms of a `caseof`.
         *
         * @param subject The result of caseSubject.
         */
        virtual void enterCaseof(const Type &subject) = 0;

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
         * @param value The type of the returned expression.
         * @param keyword The `return` keyword.
         */
        virtual void returnStatement(const Type &value, const lexer::Token &keyword) = 0;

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
         * @param target The type of the target.
         * @param name The identifier of the variable.
         * @param op The assignment operator.
         * @param value The type of the assigned expression.
         */
        virtual void assign(const Type &target, const lexer::Token &name, const lexer::Token &op,
                            const Type &value) = 0;

        /**
         * @brief Gives the type of a literal.
         *
         * @param token The literal.
         * @return The type, with the constant value when it has one.
         */
        virtual Type literal(const lexer::Token &token) = 0;

        /**
         * @brief Gives the type of a variable that is used.
         *
         * @param name The identifier.
         * @return The declared type, or the error type.
         */
        virtual Type use(const lexer::Token &name) = 0;

        /**
         * @brief Checks a call.
         *
         * @param name The identifier of the function.
         * @param arguments The type of each argument, in order.
         * @return The return type of the function, or the error type.
         */
        virtual Type call(const lexer::Token &name, const std::vector<Type> &arguments) = 0;

        /**
         * @brief Gives the type of an element of a vector or a row of a matrix.
         *
         * @param array The type that is indexed.
         * @param index The type of the index.
         * @param bracket The `[` token.
         * @return The element type, or the error type.
         */
        virtual Type subscript(const Type &array, const Type &index,
                               const lexer::Token &bracket) = 0;

        /**
         * @brief Gives the type of a transposed matrix.
         *
         * @param operand The type that is transposed.
         * @param op The transpose token.
         * @return The transposed type, or the error type.
         */
        virtual Type transpose(const Type &operand, const lexer::Token &op) = 0;

        /**
         * @brief Gives the type of an array literal.
         *
         * @param bracket The `[` token.
         * @param elements The type of each element.
         * @return The vector or matrix type, or the error type.
         */
        virtual Type arrayLiteral(const lexer::Token &bracket,
                                  const std::vector<Type> &elements) = 0;

        /**
         * @brief Gives the type of `left or right` and `left and right`.
         *
         * @param left The type of the left operand.
         * @param right The type of the right operand.
         * @param op The operator token.
         * @return bool, or the error type.
         */
        virtual Type logical(const Type &left, const Type &right, const lexer::Token &op) = 0;

        /**
         * @brief Gives the type of `not operand`.
         *
         * @param operand The type of the operand.
         * @param op The `not` token.
         * @return bool, or the error type.
         */
        virtual Type logicalNot(const Type &operand, const lexer::Token &op) = 0;

        /**
         * @brief Gives the type of a comparison.
         *
         * @param left The type of the left operand.
         * @param right The type of the right operand.
         * @param op The operator token.
         * @return bool, or the error type.
         */
        virtual Type comparison(const Type &left, const Type &right, const lexer::Token &op) = 0;

        /**
         * @brief Gives the type of a binary arithmetic operation.
         *
         * @param left The type of the left operand.
         * @param right The type of the right operand.
         * @param op The operator token.
         * @return The result type, with the constant value when both operands are constants.
         */
        virtual Type arithmetic(const Type &left, const Type &right, const lexer::Token &op) = 0;

        /**
         * @brief Gives the type of a unary plus or minus.
         *
         * @param operand The type of the operand.
         * @param op The sign token.
         * @return The result type, or the error type.
         */
        virtual Type sign(const Type &operand, const lexer::Token &op) = 0;
    };

    /**
     * @brief Actions that check nothing, for a run that only needs the syntax.
     *
     * Every function returns the error type or nothing, and no diagnostic is reported.
     */
    class NoActions final : public Actions {
    public:
        void beginFunction() override {
        }
        void defineFunction(const lexer::Token &, const std::vector<Type> &,
                            const Type &) override {
        }
        void endFunction(const lexer::Token &, const lexer::Token &, Outcomes) override {
        }
        void endProgram() override {
        }
        void syntaxError() override {
        }
        void enterScope() override {
        }
        void exitScope() override {
        }
        void enterLoop() override {
        }
        void exitLoop() override {
        }
        Type makeScalar(const lexer::Token &) override {
            return Type{};
        }
        Type makeString() override {
            return Type{};
        }
        Type makeVector(const lexer::Token &, const lexer::Token *) override {
            return Type{};
        }
        Type makeMatrix(const lexer::Token &, const lexer::Token *, const lexer::Token *) override {
            return Type{};
        }
        Type declareParameter(const Type &, const lexer::Token &) override {
            return Type{};
        }
        void initialize(const Type &, const lexer::Token &, const lexer::Token &,
                        const Type &) override {
        }
        Type forBounds(const Type &, const lexer::Token &, const lexer::Token &, const Type &,
                       const lexer::Token &, const Type &) override {
            return Type{};
        }
        Type forElements(const Type &, const lexer::Token &, const lexer::Token &,
                         const Type &) override {
            return Type{};
        }
        void declareLoopVariable(const Type &, const lexer::Token &) override {
        }
        void unreachable(const lexer::Token &) override {
        }
        void condition(const Type &, const lexer::Token &) override {
        }
        Type caseSubject(const Type &, const lexer::Token &) override {
            return Type{};
        }
        void enterCaseof(const Type &) override {
        }
        void exitCaseof() override {
        }
        void caseLabel(const lexer::Token &, const lexer::Token *) override {
        }
        void returnStatement(const Type &, const lexer::Token &) override {
        }
        Outcomes breakStatement(const lexer::Token &) override {
            return Next;
        }
        Outcomes continueStatement(const lexer::Token &) override {
            return Next;
        }
        void assign(const Type &, const lexer::Token &, const lexer::Token &,
                    const Type &) override {
        }
        Type literal(const lexer::Token &) override {
            return Type{};
        }
        Type use(const lexer::Token &) override {
            return Type{};
        }
        Type call(const lexer::Token &, const std::vector<Type> &) override {
            return Type{};
        }
        Type subscript(const Type &, const Type &, const lexer::Token &) override {
            return Type{};
        }
        Type transpose(const Type &, const lexer::Token &) override {
            return Type{};
        }
        Type arrayLiteral(const lexer::Token &, const std::vector<Type> &) override {
            return Type{};
        }
        Type logical(const Type &, const Type &, const lexer::Token &) override {
            return Type{};
        }
        Type logicalNot(const Type &, const lexer::Token &) override {
            return Type{};
        }
        Type comparison(const Type &, const Type &, const lexer::Token &) override {
            return Type{};
        }
        Type arithmetic(const Type &, const Type &, const lexer::Token &) override {
            return Type{};
        }
        Type sign(const Type &, const lexer::Token &) override {
            return Type{};
        }
    };

}  // namespace octac::semantic
