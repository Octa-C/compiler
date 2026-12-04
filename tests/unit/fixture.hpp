#pragma once

#include <cstddef>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "diagnostics.hpp"
#include "scanner.hpp"
#include "sema.hpp"
#include "type.hpp"
#include "unit.hpp"

namespace unit {

    using octac::lexer::Token;
    using octac::semantic::Scalar;
    using octac::semantic::Type;
    using octac::semantic::TypeKind;

    /**
     * @brief Scans a text into tokens, ending with the end of input token.
     */
    inline std::vector<Token> scan(const std::string &text) {
        std::ostringstream sink;
        octac::utils::DiagnosticReporter reporter("scan.oc", text, sink, false);
        octac::lexer::Scanner scanner(text, reporter);
        return scanner.tokenize();
    }

    /**
     * @brief A source text, its tokens, and a reporter that writes its diagnostics to a string.
     *
     * The tokens have real positions in the text, so a diagnostic reported at one of them shows
     * the line it came from.
     */
    class Reported {
    public:
        explicit Reported(std::string source)
            : text(std::move(source)), reporter("t.oc", text, out, false), tokens(scan(text)) {
        }
        Reported(const Reported &) = delete;
        Reported &operator=(const Reported &) = delete;

        /**
         * @brief Returns everything the reporter wrote.
         */
        std::string output() const {
            return out.str();
        }

        std::size_t errors() const {
            return reporter.errorCount();
        }

        std::size_t warnings() const {
            return reporter.warningCount();
        }

        std::string text;                           ///< the source
        std::ostringstream out;                     ///< receives the diagnostics
        octac::utils::DiagnosticReporter reporter;  ///< writes into out
        std::vector<Token> tokens;                  ///< the tokens of the source
    };

    using octac::semantic::Value;

    /**
     * @brief Wraps a type as the value of an expression that has no IR.
     */
    inline Value valueOf(const Type &type) {
        Value value;
        value.type = type;
        return value;
    }

    inline std::vector<Value> valuesOf(const std::vector<Type> &types) {
        std::vector<Value> values;
        for (const Type &type : types) {
            values.push_back(valueOf(type));
        }
        return values;
    }

    /**
     * @brief A Sema whose expression actions take and give types.
     *
     * The tests of Sema look at the types and the diagnostics, so each function here wraps its
     * types as values without IR, calls the function of Sema and returns the type of the result.
     */
    class TypedSema {
    public:
        octac::semantic::Sema inner;  ///< the Sema under test

        explicit TypedSema(octac::utils::DiagnosticReporter &reporter) : inner(reporter) {
        }

#define UNIT_FORWARD(name)                                                                         \
    template <class... Args>                                                                       \
    auto name(Args &&...args) -> decltype(inner.name(std::forward<Args>(args)...)) {               \
        return inner.name(std::forward<Args>(args)...);                                            \
    }
        UNIT_FORWARD(beginFunction)
        UNIT_FORWARD(endFunction)
        UNIT_FORWARD(endProgram)
        UNIT_FORWARD(syntaxError)
        UNIT_FORWARD(enterScope)
        UNIT_FORWARD(exitScope)
        UNIT_FORWARD(enterLoop)
        UNIT_FORWARD(exitLoop)
        UNIT_FORWARD(makeScalar)
        UNIT_FORWARD(makeString)
        UNIT_FORWARD(makeVector)
        UNIT_FORWARD(makeMatrix)
        UNIT_FORWARD(declareParameter)
        UNIT_FORWARD(declareLoopVariable)
        UNIT_FORWARD(unreachable)
        UNIT_FORWARD(exitCaseof)
        UNIT_FORWARD(caseLabel)
        UNIT_FORWARD(breakStatement)
        UNIT_FORWARD(continueStatement)
#undef UNIT_FORWARD

        void defineFunction(const Token &name, const std::vector<Type> &params,
                            const Type &result) {
            inner.defineFunction(name, params, result);
        }

        void initialize(const Type &declared, const Token &name, const Token &op,
                        const Type &value) {
            inner.initialize(declared, name, op, valueOf(value));
        }
        Type forBounds(const Type &declared, const Token &name, const Token &op, const Type &first,
                       const Token &ellipsis, const Type &last) {
            return inner.forBounds(declared, name, op, valueOf(first), ellipsis, valueOf(last));
        }
        Type forElements(const Type &declared, const Token &name, const Token &in,
                         const Type &collection) {
            return inner.forElements(declared, name, in, valueOf(collection));
        }
        void condition(const Type &type, const Token &keyword) {
            inner.ifCondition(valueOf(type), keyword);
        }
        Type caseSubject(const Type &type, const Token &keyword) {
            return inner.caseSubject(valueOf(type), keyword).type;
        }
        void enterCaseof(const Type &subject) {
            inner.enterCaseof(valueOf(subject));
        }
        void returnStatement(const Type &type, const Token &keyword) {
            inner.returnStatement(valueOf(type), keyword);
        }
        void assign(const Type &target, const Token &name, const Token &op, const Type &value) {
            inner.assign(valueOf(target), name, op, valueOf(value));
        }
        Type literal(const Token &token) {
            return inner.literal(token).type;
        }
        Type use(const Token &name) {
            return inner.use(name).type;
        }
        Type call(const Token &name, const std::vector<Type> &arguments) {
            return inner.call(name, valuesOf(arguments)).type;
        }
        Type subscript(const Type &array, const Type &index, const Token &bracket) {
            return inner.subscript(valueOf(array), valueOf(index), bracket).type;
        }
        Type transpose(const Type &operand, const Token &op) {
            return inner.transpose(valueOf(operand), op).type;
        }
        Type arrayLiteral(const Token &bracket, const std::vector<Type> &elements) {
            return inner.arrayLiteral(bracket, valuesOf(elements)).type;
        }
        Type logical(const Type &left, const Type &right, const Token &op) {
            return inner.logical(valueOf(left), valueOf(right), op).type;
        }
        Type logicalNot(const Type &operand, const Token &op) {
            return inner.logicalNot(valueOf(operand), op).type;
        }
        Type comparison(const Type &left, const Type &right, const Token &op) {
            return inner.comparison(valueOf(left), valueOf(right), op, false).type;
        }
        Type arithmetic(const Type &left, const Type &right, const Token &op) {
            return inner.arithmetic(valueOf(left), valueOf(right), op).type;
        }
        Type sign(const Type &operand, const Token &op) {
            return inner.sign(valueOf(operand), op).type;
        }
    };

    /**
     * @brief A Reported source with a Sema that reports into it.
     */
    class SemaFixture : public Reported {
    public:
        explicit SemaFixture(std::string source) : Reported(std::move(source)), sema(reporter) {
        }

        TypedSema sema;
    };

    inline Type scalarOf(Scalar scalar) {
        return octac::semantic::scalarType(scalar);
    }

    inline Type vectorOf(Scalar scalar, std::size_t length) {
        Type type;
        type.kind = TypeKind::Vector;
        type.scalar = scalar;
        type.cols = length;
        return type;
    }

    inline Type matrixOf(Scalar scalar, std::size_t rows, std::size_t cols) {
        Type type;
        type.kind = TypeKind::Matrix;
        type.scalar = scalar;
        type.rows = rows;
        type.cols = cols;
        return type;
    }

    inline Type stringType() {
        Type type;
        type.kind = TypeKind::String;
        return type;
    }

    inline Type errorType() {
        return Type{};
    }

    /**
     * @brief Tells whether a type is the scalar type given.
     */
    inline bool is(const Type &type, Scalar scalar) {
        return type.kind == TypeKind::Scalar && type.scalar == scalar;
    }

}  // namespace unit
