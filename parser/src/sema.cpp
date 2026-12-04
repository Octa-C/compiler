#include "sema.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>

namespace octac::semantic {

    using lexer::Token;
    using lexer::TokenType;
    using utils::Severity;

    Sema::Sema(utils::DiagnosticReporter &diagnostics, ir::Builder *irBuilder)
        : reporter(diagnostics), builder(irBuilder) {
    }

    // ---------------------------------------------------------------- diagnostics

    void Sema::report(Severity severity, const Token &at, const std::string &message) {
        reporter.report(severity, at.line, at.column, std::max<std::size_t>(at.value.size(), 1),
                        message);
    }

    void Sema::error(const Token &at, const std::string &message) {
        report(Severity::Error, at, message);
    }

    void Sema::warning(const Token &at, const std::string &message) {
        report(Severity::Warning, at, message);
    }

    std::string Sema::phrase(const Context &context) {
        switch (context.kind) {
        case Context::Kind::Initialization: return " in initialization of '" + context.name + "'";
        case Context::Kind::Assignment:     return " in assignment to '" + context.name + "'";
        case Context::Kind::Return:         return " in return from '" + context.name + "'";
        case Context::Kind::Argument:
            return " in argument " + std::to_string(context.index) + " of '" + context.name + "'";
        case Context::Kind::Bound:        return " in bound of '" + context.name + "'";
        case Context::Kind::LoopVariable: return " in loop variable '" + context.name + "'";
        }
        return "";
    }

    Operator Sema::operatorOf(const Token &token) {
        static const std::map<std::string, Operator> operators = {
            {"+", Operator::Add},           {"-", Operator::Subtract},
            {"*", Operator::Multiply},      {"/", Operator::Divide},
            {"%", Operator::Modulo},        {".*", Operator::ElementMultiply},
            {"./", Operator::ElementDivide}};
        std::string text = token.value;
        if (token.type == TokenType::Assignment) {
            text.pop_back();  // += is +
        }
        return operators.at(text);
    }

    // ---------------------------------------------------------------- scopes

    void Sema::syntaxError() {
        functionBroken = true;
        if (current.empty()) {
            headerBroken = true;
        }
    }

    void Sema::enterScope() {
        symbols.enterScope();
    }

    void Sema::exitScope() {
        symbols.exitScope();
    }

    // ---------------------------------------------------------------- types

    std::optional<std::size_t> Sema::dimension(const Token &size) {
        // strtoull gives ULLONG_MAX for a value that does not fit, which is also too large
        const unsigned long long value = std::strtoull(size.value.c_str(), nullptr, 10);
        if (value == 0) {
            error(size, "dimension must be a positive integer");
            return std::nullopt;
        }
        if (value > INT32_MAX) {
            error(size, "dimension is too large");
            return std::nullopt;
        }
        return static_cast<std::size_t>(value);
    }

    Type Sema::makeScalar(const Token &name) {
        return scalarType(scalarFromName(name.value));
    }

    Type Sema::makeString() {
        Type result;
        result.kind = TypeKind::String;
        return result;
    }

    Type Sema::makeVector(const Token &scalar, const Token *size) {
        Type result;
        result.scalar = scalarFromName(scalar.value);
        result.kind = TypeKind::Vector;
        if (size != nullptr) {
            const std::optional<std::size_t> cols = dimension(*size);
            if (!cols) {
                return Type{};  // a bad size makes the whole type an error
            }
            result.cols = *cols;
        }
        return result;
    }

    Type Sema::makeMatrix(const Token &scalar, const Token *rows, const Token *cols) {
        Type result;
        result.scalar = scalarFromName(scalar.value);
        result.kind = TypeKind::Matrix;
        if (rows != nullptr && cols != nullptr) {
            // both sizes are read, so that each bad one is reported
            const std::optional<std::size_t> r = dimension(*rows);
            const std::optional<std::size_t> c = dimension(*cols);
            if (!r || !c) {
                return Type{};
            }
            result.rows = *r;
            result.cols = *c;
        }
        return result;
    }

    void Sema::declare(const Type &declared, const Token &name, SymbolKind kind) {
        if (const Symbol *previous = symbols.lookupCurrent(name.value)) {
            error(name, "redeclaration of '" + name.value + "'");
            reporter.note(previous->line, previous->column, name.value.size(),
                          "'" + name.value + "' was first declared here");
            return;
        }
        symbols.declare(
            Symbol{name.value, kind, declared, symbols.level(), name.line, name.column});
    }

    // ---------------------------------------------------------------- conversions

    void Sema::convert(const Type &from, const Type &to, const Token &where,
                       const Context &context) {
        convert(from, from.values, to, where, context);
    }

    void Sema::convert(const Type &from, const std::vector<Constant> &constants, const Type &to,
                       const Token &where, const Context &context) {
        if (isError(from) || isError(to)) {
            return;
        }
        const std::string suffix = phrase(context);
        const bool boolAndNumber = (from.scalar == Scalar::Bool) != (to.scalar == Scalar::Bool);
        if (!sameShape(from, to) || (from.kind != TypeKind::String && boolAndNumber)) {
            error(where,
                  "cannot convert '" + typeName(from) + "' to '" + typeName(to) + "'" + suffix);
            return;
        }
        if (from.kind == TypeKind::String) {
            return;
        }
        if (!constants.empty()) {
            // a constant is judged by its value, not by its type
            for (const Constant &value : constants) {
                if (!fits(value, to.scalar)) {
                    warning(where, "constant " + constantText(value) + " does not fit in '" +
                                       scalarName(to.scalar) + "'" + suffix);
                    return;
                }
            }
            return;
        }
        if (!narrowing(from.scalar, to.scalar)) {
            return;
        }
        std::string effect = "may lose precision";  // a float to a float, an integer to a float
        if (isFloat(from.scalar) && !isFloat(to.scalar)) {
            effect = "truncates";
        } else if (!isFloat(to.scalar)) {
            effect = "may truncate";  // an integer to a narrower integer
        }
        warning(where, "implicit conversion from '" + typeName(from) + "' to '" + typeName(to) +
                           "' " + effect + suffix);
    }

}  // namespace octac::semantic
