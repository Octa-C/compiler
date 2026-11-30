#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "actions.hpp"
#include "diagnostics.hpp"
#include "fold.hpp"
#include "symbol_table.hpp"
#include "token.hpp"
#include "type.hpp"

namespace octac::semantic {

    /**
     * @brief The semantic analysis of OctaC, run as the parser reads the program.
     *
     * Sema implements the action symbols. It keeps the scopes, the functions defined so far and
     * the context of the statement being read, and reports every diagnostic the moment it is
     * found, in the order of the source.
     *
     * After a syntax error, an expression may refer to a name whose declaration was skipped
     * while the parser recovered. Sema does not report an undeclared variable in the rest of
     * that function, and does not report an undeclared function once a function header was
     * skipped, so that one syntax error does not bring a chain of unrelated errors.
     */
    class Sema final : public Actions {
    public:
        /**
         * @param diagnostics Receives every error, warning and note.
         */
        explicit Sema(utils::DiagnosticReporter &diagnostics);

        void beginFunction() override;
        void defineFunction(const lexer::Token &name, const std::vector<Type> &params,
                            const Type &result) override;
        void endFunction(const lexer::Token &name, const lexer::Token &closing,
                         Outcomes body) override;
        void endProgram() override;
        void syntaxError() override;
        void enterScope() override;
        void exitScope() override;
        void enterLoop() override;
        void exitLoop() override;
        Type makeScalar(const lexer::Token &name) override;
        Type makeString() override;
        Type makeVector(const lexer::Token &scalar, const lexer::Token *size) override;
        Type makeMatrix(const lexer::Token &scalar, const lexer::Token *rows,
                        const lexer::Token *cols) override;
        Type declareParameter(const Type &type, const lexer::Token &name) override;
        void initialize(const Type &declared, const lexer::Token &name, const lexer::Token &op,
                        const Type &value) override;
        Type forBounds(const Type &declared, const lexer::Token &name, const lexer::Token &op,
                       const Type &first, const lexer::Token &ellipsis, const Type &last) override;
        Type forElements(const Type &declared, const lexer::Token &name, const lexer::Token &in,
                         const Type &collection) override;
        void declareLoopVariable(const Type &type, const lexer::Token &name) override;
        void unreachable(const lexer::Token &first) override;
        void condition(const Type &type, const lexer::Token &keyword) override;
        Type caseSubject(const Type &type, const lexer::Token &keyword) override;
        void enterCaseof(const Type &subject) override;
        void exitCaseof() override;
        void caseLabel(const lexer::Token &first, const lexer::Token *number) override;
        void returnStatement(const Type &value, const lexer::Token &keyword) override;
        Outcomes breakStatement(const lexer::Token &keyword) override;
        Outcomes continueStatement(const lexer::Token &keyword) override;
        void assign(const Type &target, const lexer::Token &name, const lexer::Token &op,
                    const Type &value) override;
        Type literal(const lexer::Token &token) override;
        Type use(const lexer::Token &name) override;
        Type call(const lexer::Token &name, const std::vector<Type> &arguments) override;
        Type subscript(const Type &array, const Type &index, const lexer::Token &bracket) override;
        Type transpose(const Type &operand, const lexer::Token &op) override;
        Type arrayLiteral(const lexer::Token &bracket, const std::vector<Type> &elements) override;
        Type logical(const Type &left, const Type &right, const lexer::Token &op) override;
        Type logicalNot(const Type &operand, const lexer::Token &op) override;
        Type comparison(const Type &left, const Type &right, const lexer::Token &op) override;
        Type arithmetic(const Type &left, const Type &right, const lexer::Token &op) override;
        Type sign(const Type &operand, const lexer::Token &op) override;

    private:
        /// Where a case label value first appears, to find duplicates.
        struct Label {
            lexer::Token token;  ///< where the label first appears
            std::size_t length;  ///< how long it is as written
        };

        /// The `caseof` being read: the type of its value and the labels read so far.
        struct Caseof {
            Type subject;                          ///< the type the labels are compared with
            std::map<long long, Label> integers;   ///< the labels of an integer or bool value
            std::map<double, Label> reals;         ///< the labels of a floating value
            std::map<std::string, Label> strings;  ///< the labels of a string value
        };

        /// Where a value is converted to a type, which decides the wording of a diagnostic.
        struct Context {
            /// What the value is used for.
            enum class Kind {
                Initialization,  ///< the initial value of a variable
                Assignment,      ///< the value assigned to a variable
                Return,          ///< the value of a return statement
                Argument,        ///< an argument of a call
                Bound,           ///< a bound of a counting loop
                LoopVariable     ///< the elements a loop variable takes
            };

            Kind kind;              ///< what the value is used for
            std::string name;       ///< the variable, the function or the loop variable
            std::size_t index = 0;  ///< the number of the argument, counted from 1
        };

        utils::DiagnosticReporter &reporter;  ///< receives every diagnostic
        SymbolTable symbols;                  ///< the variables and parameters in scope
        std::unordered_map<std::string, Function> functions;  ///< functions defined so far
        std::vector<Caseof> caseofs;                          ///< the open caseofs, innermost last
        lexer::Token end{};   ///< the closing brace of the last function, for a missing main
        std::string current;  ///< the name of the function being read
        Type returnType;      ///< the return type of the function being read
        int loops = 0;        ///< how many loops enclose the current statement
        bool functionBroken = false;  ///< a syntax error occurred in the function being read
        bool headerBroken = false;    ///< a syntax error occurred in a function header

        /**
         * @brief Reports a diagnostic at a token.
         *
         * @param severity How serious the diagnostic is.
         * @param at The token the caret marker is drawn under.
         * @param message The text of the diagnostic.
         */
        void report(utils::Severity severity, const lexer::Token &at, const std::string &message);

        /**
         * @brief Reports an error at a token.
         */
        void error(const lexer::Token &at, const std::string &message);

        /**
         * @brief Reports a warning at a token.
         */
        void warning(const lexer::Token &at, const std::string &message);

        /**
         * @brief Checks a dimension written in a type.
         *
         * @param size The INT token.
         * @return The dimension, or std::nullopt after an error.
         */
        std::optional<std::size_t> dimension(const lexer::Token &size);

        /**
         * @brief Declares a name in the innermost scope, or reports that it is declared.
         *
         * @param declared The type of the name.
         * @param name The identifier.
         * @param kind Whether it is a variable or a parameter.
         */
        void declare(const Type &declared, const lexer::Token &name, SymbolKind kind);

        /**
         * @brief Checks that a value of one type can be stored in another.
         *
         * Reports an error when the types do not convert, and a warning when the conversion
         * loses information.
         *
         * @param from The type of the value.
         * @param to The type it is stored in.
         * @param where The token the diagnostic is reported at.
         * @param context Where the conversion happens.
         */
        void convert(const Type &from, const Type &to, const lexer::Token &where,
                     const Context &context);

        /**
         * @brief Checks that a value whose constants are given apart can be stored in a type.
         *
         * Used when the constants are not the ones of @p from alone, as for a loop variable,
         * which takes every element of a collection. Each constant is judged by its value. When
         * there are none, the conversion is judged by the two types.
         *
         * @param from The type of the value.
         * @param constants The known constants of the value, every element of it.
         * @param to The type it is stored in.
         * @param where The token the diagnostic is reported at.
         * @param context Where the conversion happens.
         */
        void convert(const Type &from, const std::vector<Constant> &constants, const Type &to,
                     const lexer::Token &where, const Context &context);

        /**
         * @brief Gives the type of a binary arithmetic operation.
         *
         * @param op The operator.
         * @param left The type of the left operand.
         * @param right The type of the right operand.
         * @param at The token of the operator as written, which diagnostics are reported at.
         * @return The result type, with the constant value when both operands are constants.
         */
        Type binary(Operator op, const Type &left, const Type &right, const lexer::Token &at);

        /**
         * @brief Describes where a conversion happens, to complete a message.
         *
         * @param context Where the conversion happens.
         * @return Text such as " in initialization of 'x'", which starts with a space.
         */
        static std::string phrase(const Context &context);

        /**
         * @brief Reports operands that an operator does not take.
         *
         * @return The error type.
         */
        Type invalidOperands(const Type &left, const Type &right, const lexer::Token &op);

        /**
         * @brief Reports operands whose sizes do not fit the operator.
         *
         * @return The error type.
         */
        Type dimensionMismatch(const Type &left, const Type &right, const lexer::Token &op);
    };

}  // namespace octac::semantic
