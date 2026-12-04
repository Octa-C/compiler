#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "actions.hpp"
#include "builder.hpp"
#include "diagnostics.hpp"
#include "fold.hpp"
#include "symbol_table.hpp"
#include "token.hpp"
#include "type.hpp"
#include "value.hpp"

namespace octac::semantic {

    /**
     * @brief The semantic analysis of OctaC and the building of its IR, run as the parser reads
     *        the program.
     *
     * Sema implements the action symbols. It keeps the scopes, the functions defined so far and
     * the context of the statement being read, and reports every diagnostic the moment it is
     * found, in the order of the source.
     *
     * After a syntax error, an expression may refer to a name whose declaration was skipped
     * while the parser recovered. Sema does not report an undeclared variable in the rest of
     * that function, and does not report an undeclared function once a function header was
     * skipped, so that one syntax error does not bring a chain of unrelated errors.
     *
     * When it is given an ir::Builder, Sema also writes the IR of every construct it accepts.
     * Once any error has been reported nothing more is written, because the program is not
     * going to be compiled.
     */
    class Sema final : public Actions {
    public:
        /**
         * @param diagnostics Receives every error, warning and note.
         * @param irBuilder Receives the IR, or nullptr when only the checks are wanted. The caller
         *        must keep it alive for the lifetime of Sema.
         */
        explicit Sema(utils::DiagnosticReporter &diagnostics, ir::Builder *irBuilder = nullptr);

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
                        const Value &value) override;
        Type forBounds(const Type &declared, const lexer::Token &name, const lexer::Token &op,
                       const Value &first, const lexer::Token &ellipsis,
                       const Value &last) override;
        Type forElements(const Type &declared, const lexer::Token &name, const lexer::Token &in,
                         const Value &collection) override;
        void declareLoopVariable(const Type &type, const lexer::Token &name) override;
        void unreachable(const lexer::Token &first) override;
        void beginIf() override;
        void ifCondition(const Value &condition, const lexer::Token &keyword) override;
        void endBranch() override;
        void endIf() override;
        void beginUntil() override;
        void untilCondition(const Value &condition, const lexer::Token &keyword) override;
        void beginDo() override;
        void endDoBody() override;
        void doCondition(const Value &condition, const lexer::Token &keyword) override;
        void endLoop() override;
        Value caseSubject(const Value &value, const lexer::Token &keyword) override;
        void enterCaseof(const Value &subject) override;
        void endCase() override;
        void exitCaseof() override;
        void caseLabel(const lexer::Token &first, const lexer::Token *number) override;
        void returnStatement(const Value &value, const lexer::Token &keyword) override;
        Outcomes breakStatement(const lexer::Token &keyword) override;
        Outcomes continueStatement(const lexer::Token &keyword) override;
        void assign(const Value &target, const lexer::Token &name, const lexer::Token &op,
                    const Value &value) override;
        Value literal(const lexer::Token &token) override;
        Value use(const lexer::Token &name) override;
        Value call(const lexer::Token &name, const std::vector<Value> &arguments) override;
        Value subscript(const Value &array, const Value &index,
                        const lexer::Token &bracket) override;
        Value transpose(const Value &operand, const lexer::Token &op) override;
        Value arrayLiteral(const lexer::Token &bracket,
                           const std::vector<Value> &elements) override;
        Value group(const Value &value) override;
        void beginLogical(const Value &left, const lexer::Token &op) override;
        Value logical(const Value &left, const Value &right, const lexer::Token &op) override;
        Value logicalNot(const Value &operand, const lexer::Token &op) override;
        Value comparison(const Value &left, const Value &right, const lexer::Token &op,
                         bool negated) override;
        Value arithmetic(const Value &left, const Value &right, const lexer::Token &op) override;
        Value sign(const Value &operand, const lexer::Token &op) override;

    private:
        /// Where a case label value first appears, to find duplicates.
        struct Label {
            lexer::Token token;  ///< where the label first appears
            std::size_t length;  ///< how long it is as written
        };

        /// The `caseof` being read: its value, the labels read so far and where its code goes.
        struct Caseof {
            Type subject;                          ///< the type the labels are compared with
            std::map<long long, Label> integers;   ///< the labels of an integer or bool value
            std::map<double, Label> reals;         ///< the labels of a floating value
            std::map<std::string, Label> strings;  ///< the labels of a string value
            ir::ValueId value = ir::kNone;  ///< the value, an i64, an f64, a bool or a string
            ir::BlockId next = ir::kNone;   ///< the test of the next `case`, or the default
        };

        /// What `break` and `continue` jump to inside a loop or a `caseof`.
        struct Target {
            /// The statement the target belongs to.
            enum class Kind { Until, Do, For, Caseof };

            Kind kind = Kind::Until;             ///< the statement
            ir::BlockId head = ir::kNone;        ///< the test of an `until`, or the body of a `do`
            ir::BlockId body = ir::kNone;        ///< the first block of the body
            ir::BlockId latch = ir::kNone;       ///< where `continue` goes
            ir::BlockId exit = ir::kNone;        ///< where `break` goes and the statement ends
            ir::ValueId counter = ir::kNone;     ///< the hidden counter of a `for`
            ir::ValueId limit = ir::kNone;       ///< the last value of a counting `for`
            ir::ValueId collection = ir::kNone;  ///< the array a `for ... in` goes through
            ir::ValueId variable = ir::kNone;    ///< the loop variable of a `for`
            Type variableType;                   ///< the type of that variable
            Type collectionType;                 ///< the type of the collection
            bool counting = false;               ///< whether a `for` counts between two bounds
            ir::ValueId first = ir::kNone;       ///< the first value of a counting `for`
        };

        /// An `if` statement being read.
        struct IfContext {
            ir::BlockId end = ir::kNone;   ///< where every branch ends
            ir::BlockId next = ir::kNone;  ///< where the code goes when the condition is false
        };

        /// The right operand of an `and` or `or` being read.
        struct LogicalContext {
            ir::ValueId slot = ir::kNone;  ///< holds the result
            ir::BlockId join = ir::kNone;  ///< where both ways meet
        };

        /// A parameter that was declared and waits for the function to be defined.
        struct PendingParam {
            Type type;          ///< the type of the parameter
            lexer::Token name;  ///< the identifier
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
        ir::Builder *builder;                 ///< receives the IR, or nullptr
        SymbolTable symbols;                  ///< the variables and parameters in scope
        std::unordered_map<std::string, Function> functions;  ///< functions defined so far
        std::vector<Caseof> caseofs;                          ///< the open caseofs, innermost last
        std::vector<Target> targets;                          ///< the open loops and caseofs
        std::vector<IfContext> ifs;                           ///< the open `if` statements
        std::vector<LogicalContext> logicals;                 ///< the open `and` and `or` operands
        std::vector<PendingParam> pending;                    ///< the parameters not yet in the IR
        lexer::Token end{};   ///< the closing brace of the last function, for a missing main
        std::string current;  ///< the name of the function being read
        Type returnType;      ///< the return type of the function being read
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
         * @brief Checks that a condition is a bool.
         */
        void checkCondition(const Type &type, const lexer::Token &keyword);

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

        /**
         * @brief Gives which operator an arithmetic token or a compound assignment stands for.
         *
         * @throws std::out_of_range If the token is neither.
         */
        static Operator operatorOf(const lexer::Token &token);

        /**
         * @brief Tells whether the innermost loop or caseof has its blocks in the IR.
         */
        bool inEmittedLoop() const;

        /**
         * @brief Remembers the value of a case label, and reports a duplicate or a value that does
         * not fit.
         */
        void recordLabel(const lexer::Token &first, const std::string &text, const Constant &value,
                         Caseof &caseof);

        /**
         * @brief Gives the function a call names, or nullptr after reporting why there is none.
         */
        const Function *callee(const lexer::Token &name);

        /**
         * @brief Checks the number of arguments of a call, and that each converts to its parameter.
         */
        void checkArguments(const lexer::Token &name, const Function &function,
                            const std::vector<Value> &arguments);

        /**
         * @brief Gives the type of an array literal, or std::nullopt after an invalid one.
         */
        std::optional<Type> literalType(const lexer::Token &bracket,
                                        const std::vector<Value> &elements);

        /**
         * @brief Gives the result of an operator on two types that are not both strings, without
         * folding.
         */
        Type operandsResult(Operator op, const Type &left, const Type &right,
                            const lexer::Token &at);

        /**
         * @brief Adds the constant value to a result when both operands are scalar constants.
         */
        Type fold(Operator op, const Type &left, const Type &right, Type result,
                  const lexer::Token &at);

        // ---- the IR: shared operations, in emit.cpp

        /**
         * @brief Tells whether IR is being written: a builder exists, a function is open, and
         *        no error has been reported.
         */
        bool emitting() const;

        /**
         * @brief Gives the IR type of a scalar type.
         */
        static ir::Type irType(Scalar scalar);

        /**
         * @brief Gives the shape of an array type, or an empty shape for any other type.
         */
        static ir::Shape irShape(const Type &type);

        /**
         * @brief Gives the IR type of a value of a type: a scalar IR type, or Ptr.
         */
        static ir::Type irTypeOf(const Type &type);

        /**
         * @brief Writes a constant of an IR type.
         */
        ir::ValueId constantId(const Constant &value, ir::Type type);

        /**
         * @brief Gives a scalar value converted to a scalar type, loading and materializing it.
         */
        ir::ValueId scalarId(const Value &value, Scalar as);

        /**
         * @brief Gives the address of a string value.
         */
        ir::ValueId stringId(const Value &value);

        /**
         * @brief Gives the address of the array of a value, making it when it is a constant.
         */
        ir::ValueId arrayId(const Value &value);

        /**
         * @brief Gives the address of the array of a value, with its elements as another scalar.
         */
        ir::ValueId arrayAs(const Value &value, Scalar as);

        /**
         * @brief Makes storage for an array of a type.
         */
        ir::ValueId temporary(const Type &type);

        /**
         * @brief Stores a value into a variable, an element or a row of a type.
         *
         * @param address The slot of a scalar, or the array that receives the value.
         * @param type The type of the target.
         * @param value The value.
         */
        void storeInto(ir::ValueId address, const Type &type, const Value &value);

        // ---- the IR: functions, in emit_func.cpp

        /**
         * @brief Opens a function with its parameters, when IR is wanted and no error was reported.
         */
        void emitFunctionStart(const lexer::Token &name, const Type &result);

        /**
         * @brief Returns the zero value of the return type.
         */
        void emitZeroReturn();

        /**
         * @brief Closes the function, returning zero from a path that reaches its end.
         */
        void emitFunctionEnd();

        /**
         * @brief Writes a `return`.
         */
        void emitReturn(const Value &value);

        // ---- the IR: expressions, in emit_expr.cpp

        /**
         * @brief Writes a string literal.
         */
        ir::ValueId emitString(const lexer::Token &token);

        /**
         * @brief Writes a call, and gives its result.
         */
        ir::ValueId emitCall(const lexer::Token &name, const Function &function,
                             const std::vector<Value> &arguments);

        /**
         * @brief Writes the access to an element or a row, into @p result.
         */
        void emitSubscript(const Value &array, const Value &index, Value &result);

        /**
         * @brief Writes a transpose into new storage of the result type.
         */
        ir::ValueId emitTranspose(const Value &operand, const Type &result);

        /**
         * @brief Writes an array literal that has an element which is not a constant.
         */
        ir::ValueId emitArrayLiteral(const Type &type, const std::vector<Value> &elements);

        /**
         * @brief Writes the left operand of `and` or `or`, and the branch around the right one.
         */
        LogicalContext emitShortCircuit(const Value &left, const lexer::Token &op);

        /**
         * @brief Writes the right operand of `and` or `or`, and gives the result.
         */
        ir::ValueId emitLogical(const LogicalContext &context, const Value &right);

        /**
         * @brief Writes `not`.
         */
        ir::ValueId emitNot(const Value &operand);

        /**
         * @brief Writes a comparison.
         */
        ir::ValueId emitComparison(const Value &left, const Value &right, const lexer::Token &op,
                                   bool negated);

        /**
         * @brief Writes a unary plus or minus with the type the checks gave it.
         */
        ir::ValueId emitSign(const Value &operand, const Type &result, bool negate);

        /**
         * @brief Gives the IR of a binary operation with the type the checks gave it.
         */
        Value emitBinary(Operator op, const Value &left, const Value &right, const Type &result);

        // ---- the IR: statements, in emit_stmt.cpp

        /**
         * @brief Makes the storage of a variable and stores its initial value.
         */
        void emitVariable(const Type &type, const lexer::Token &name, const Value &value);

        /**
         * @brief Writes an assignment. @p stored is the type of the value that is assigned.
         */
        void emitAssign(const Value &target, const lexer::Token &op, const Value &value,
                        const Type &stored);

        /**
         * @brief Makes the block where an `if` ends.
         */
        void emitIfStart(IfContext &context);

        /**
         * @brief Branches on the condition of an `if` or an `elseif`.
         */
        void emitIfCondition(const Value &condition, IfContext &context);

        /**
         * @brief Ends a branch and continues where its condition is false.
         */
        void emitBranchEnd(IfContext &context);

        /**
         * @brief Ends an `if` statement.
         */
        void emitIfEnd(const IfContext &context);

        /**
         * @brief Starts an `until` loop.
         */
        void emitUntilStart(Target &target);

        /**
         * @brief Branches on the condition of an `until` loop.
         */
        void emitUntilCondition(const Value &condition, const Target &target);

        /**
         * @brief Starts a `do ... until` loop.
         */
        void emitDoStart(Target &target);

        /**
         * @brief Ends the body of a `do ... until` loop.
         */
        void emitDoBodyEnd(const Target &target);

        /**
         * @brief Branches on the condition of a `do ... until` loop.
         */
        void emitDoCondition(const Value &condition, const Target &target);

        /**
         * @brief Ends an `until` or a `for` loop after its body.
         */
        void emitLoopEnd(Target &target);

        /**
         * @brief Writes the bounds of a counting `for`.
         */
        void emitForBounds(const Type &type, const Value &first, const Value &last, Target &target);

        /**
         * @brief Writes the collection of a `for ... in`.
         */
        void emitForElements(const Value &collection, Target &target);

        /**
         * @brief Declares the variable of a `for` loop in the IR and writes the head of the loop.
         */
        void beginFor(const Type &type, const lexer::Token &name);

        /**
         * @brief Writes the head of a loop that counts between two bounds.
         */
        void beginCountingFor(Target &target);

        /**
         * @brief Writes the head of a loop over the elements or rows of an array.
         */
        void beginElementFor(Target &target);

        /**
         * @brief Writes the code that ends a `for` loop, after its body.
         */
        void endFor(Target &target);

        /**
         * @brief Writes the value of a `caseof` and makes the block where it ends.
         */
        void emitCaseofStart(const Value &subject, Caseof &caseof, Target &target);

        /**
         * @brief Writes the test of a case label.
         */
        void emitCaseTest(const std::string &text, const Constant &value, Caseof &caseof);

        /**
         * @brief Ends a `case` arm and continues with the next test.
         */
        void emitCaseEnd(const Target &target, Caseof &caseof);

        /**
         * @brief Ends a `caseof`.
         */
        void emitCaseofEnd(const Target &target);

        /**
         * @brief Jumps to a block, for `break` and `continue`.
         */
        void emitJump(ir::BlockId target);
    };

}  // namespace octac::semantic
