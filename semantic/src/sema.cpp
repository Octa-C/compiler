#include "sema.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace octac::semantic {

    using lexer::Token;
    using lexer::TokenType;
    using utils::Severity;

    namespace {

        /**
         * @brief Gives a variable the sizes of the value it was initialized with.
         *
         * @param declared The declared type.
         * @param value The type of the initial value.
         * @return @p declared with each size that is not written taken from @p value.
         */
        Type withSizes(const Type &declared, const Type &value) {
            if (isArray(declared) && sameShape(declared, value)) {
                return merge(declared, value);
            }
            return declared;
        }

        /**
         * @brief Tells which operator an arithmetic token or a compound assignment stands for.
         *
         * @param token A token the parser passes for an arithmetic operator: `+`, `-`, `*`, `/`,
         *        `%`, `.*` or `./`, or a compound assignment such as `+=`, which stands for `+`.
         * @return The operator.
         * @throws std::out_of_range If the token is none of those.
         */
        Operator operatorOf(const Token &token) {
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

        /**
         * @brief Tells whether a case label can be compared with the value of a caseof.
         *
         * @param subject The type of the value of the caseof.
         * @param label The type of the label.
         * @return true if both are strings, or neither is a string and both or neither are bool.
         */
        bool comparable(const Type &subject, const Type &label) {
            if (subject.kind == TypeKind::String || label.kind == TypeKind::String) {
                return subject.kind == label.kind;
            }
            return isBool(subject) == isBool(label);
        }

        /**
         * @brief Gives the value of a constant as a double.
         */
        double real(const Constant &value) {
            return value.real ? value.number : static_cast<double>(value.integer);
        }

        /**
         * @brief Tells whether a constant is zero.
         */
        bool isZero(const Constant &value) {
            return value.real ? value.number == 0.0 : value.integer == 0;
        }

        /**
         * @brief Writes the message for a constant result that does not fit its type.
         *
         * @param value The exact result, written out.
         * @param scalar The type it should fit.
         * @return The message.
         */
        std::string overflow(const std::string &value, Scalar scalar) {
            return "overflow in constant expression: " + value + " does not fit in '" +
                   scalarName(scalar) + "'";
        }

    }  // namespace

    Sema::Sema(utils::DiagnosticReporter &diagnostics) : reporter(diagnostics) {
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

    // ---------------------------------------------------------------- functions and scopes

    void Sema::beginFunction() {
        functionBroken = false;
        current.clear();
    }

    void Sema::defineFunction(const Token &name, const std::vector<Type> &params,
                              const Type &written) {
        Type result = written;
        if (!isSized(result)) {
            error(name, "return type of '" + name.value + "' must have a known size, got '" +
                            typeName(result) + "'");
            result = Type{};
        }
        current = name.value;
        returnType = result;
        if (name.value == "main" &&
            (!params.empty() || result.kind != TypeKind::Scalar || result.scalar != Scalar::I32)) {
            error(name, "'main' must have no parameters and return 'i32'");
        }
        const auto previous = functions.find(name.value);
        if (previous != functions.end()) {
            error(name, "redefinition of function '" + name.value + "'");
            reporter.note(previous->second.line, previous->second.column, name.value.size(),
                          "'" + name.value + "' was first defined here");
            return;
        }
        functions.emplace(name.value, Function{params, result, name.line, name.column});
    }

    void Sema::endFunction(const Token &name, const Token &closing, Outcomes body) {
        end = closing;
        // main is allowed to end without a return: it then returns 0
        if ((body & Next) != 0 && name.value != "main") {
            warning(closing, "control reaches the end of function '" + name.value +
                                 "' without returning a value; it returns the zero value of '" +
                                 typeName(returnType) + "'");
        }
        current.clear();
    }

    void Sema::endProgram() {
        if (!headerBroken && end.line != 0 && functions.count("main") == 0) {
            error(end, "program has no 'main' function");
        }
    }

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

    void Sema::enterLoop() {
        ++loops;
    }

    void Sema::exitLoop() {
        --loops;
    }

    // ---------------------------------------------------------------- types and declarations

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

    Type Sema::declareParameter(const Type &type, const Token &name) {
        if (!isSized(type)) {
            error(name, "parameter '" + name.value + "' must have a known size, got '" +
                            typeName(type) + "'");
            declare(Type{}, name, SymbolKind::Parameter);
            return Type{};
        }
        declare(type, name, SymbolKind::Parameter);
        return type;
    }

    void Sema::initialize(const Type &declared, const Token &name, const Token &op,
                          const Type &value) {
        if (op.value != "=") {
            error(op, "'" + op.value + "' cannot be used in a declaration");
        } else {
            convert(value, declared, name, Context{Context::Kind::Initialization, name.value, 0});
        }
        // a size that the initial value does not give is unknown, and nothing is checked on it
        const Type stored = withSizes(declared, value);
        declare(isSized(stored) ? stored : Type{}, name, SymbolKind::Variable);
    }

    Type Sema::forBounds(const Type &declared, const Token &name, const Token &op,
                         const Type &first, const Token &ellipsis, const Type &last) {
        // FOR ( T i = a ... b ) counts from a to b, so i must be an integer
        const bool plain = op.value == "=";
        if (!plain) {
            error(op, "'" + op.value + "' cannot be used in a declaration");
        }
        if (!isInteger(declared)) {
            error(name, "loop variable '" + name.value + "' must have an integer type, got '" +
                            typeName(declared) + "'");
        } else if (plain) {
            const Context context{Context::Kind::Bound, name.value, 0};
            convert(first, declared, op, context);
            convert(last, declared, ellipsis, context);
        }
        return declared;
    }

    Type Sema::forElements(const Type &declared, const Token &name, const Token &in,
                           const Type &collection) {
        // FOR ( T x IN a ) takes each element of a vector, or each row of a matrix
        if (isArray(collection)) {
            // the variable takes every element, so every constant of the collection is checked
            const Type each = element(collection);
            convert(each, collection.values, declared, name,
                    Context{Context::Kind::LoopVariable, name.value, 0});
            return withSizes(declared, each);
        }
        if (!isError(collection)) {
            error(in, "cannot loop over '" + typeName(collection) + "'");
        }
        return isSized(declared) ? declared : Type{};
    }

    void Sema::declareLoopVariable(const Type &type, const Token &name) {
        declare(type, name, SymbolKind::Variable);
    }

    // ---------------------------------------------------------------- statements

    void Sema::unreachable(const Token &first) {
        warning(first, "unreachable code");
    }

    void Sema::condition(const Type &type, const Token &keyword) {
        if (isError(type) || isBool(type)) {
            return;
        }
        error(keyword, "condition must be 'bool', got '" + typeName(type) + "'");
    }

    Type Sema::caseSubject(const Type &type, const Token &keyword) {
        if (!isError(type) && type.kind != TypeKind::Scalar && type.kind != TypeKind::String) {
            error(keyword,
                  "caseof value must be a scalar or a string, got '" + typeName(type) + "'");
            return Type{};  // the labels cannot be checked against it
        }
        return type;
    }

    void Sema::enterCaseof(const Type &subject) {
        caseofs.push_back(Caseof{subject, {}, {}, {}});
    }

    void Sema::exitCaseof() {
        caseofs.pop_back();
    }

    void Sema::caseLabel(const Token &first, const Token *number) {
        const std::string text = number != nullptr ? first.value + number->value : first.value;
        const Type type = literal(number != nullptr ? *number : first);
        const bool negative = number != nullptr && first.value == "-";
        Caseof &caseof = caseofs.back();
        const Type &subject = caseof.subject;
        const std::size_t length = text.size();

        if (isError(subject) || isError(type)) {
            return;
        }
        const bool floatForInteger = isInteger(subject) && isNumber(type) && isFloat(type.scalar);
        if (!comparable(subject, type) || floatForInteger) {
            reporter.error(first.line, first.column, length,
                           "case label '" + text + "' cannot be compared with '" +
                               typeName(subject) + "'");
            return;
        }

        // a label is a duplicate when an earlier label of the same caseof has the same value
        const auto remember = [&](auto &seen, const auto &key) {
            const auto previous = seen.find(key);
            if (previous == seen.end()) {
                seen.emplace(key, Label{first, length});
                return;
            }
            reporter.error(first.line, first.column, length, "duplicate case label '" + text + "'");
            reporter.note(previous->second.token.line, previous->second.token.column,
                          previous->second.length, "first used here");
        };

        if (subject.kind == TypeKind::String) {
            remember(caseof.strings, text);
        } else if (isBool(subject)) {
            remember(caseof.integers, type.values[0].integer);
        } else {
            Constant value = type.values[0];
            if (negative) {
                value.integer = -value.integer;
                value.number = -value.number;
            }
            if (!fits(value, subject.scalar)) {
                reporter.warning(first.line, first.column, length,
                                 "constant " + constantText(value) + " does not fit in '" +
                                     typeName(subject) + "' in case label");
            }
            if (isFloat(subject.scalar)) {
                // compared as reals, so 1 and 1.0 are the same label, and so are 0.0 and -0.0
                const double exact = real(value);
                remember(caseof.reals, exact == 0.0 ? 0.0 : exact);
            } else {
                remember(caseof.integers, value.integer);
            }
        }
    }

    void Sema::returnStatement(const Type &value, const Token &keyword) {
        convert(value, returnType, keyword, Context{Context::Kind::Return, current, 0});
    }

    Outcomes Sema::breakStatement(const Token &keyword) {
        if (loops == 0 && caseofs.empty()) {
            error(keyword, "'break' is not inside a loop or caseof");
            return Next;
        }
        return Breaks;
    }

    Outcomes Sema::continueStatement(const Token &keyword) {
        if (loops == 0) {
            error(keyword, "'continue' is not inside a loop");
            return Next;
        }
        return Continues;
    }

    void Sema::assign(const Type &target, const Token &name, const Token &op, const Type &value) {
        // x += e is checked as x = x + e
        const Type stored = op.value == "=" ? value : binary(operatorOf(op), target, value, op);
        convert(stored, target, name, Context{Context::Kind::Assignment, name.value, 0});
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

    // ---------------------------------------------------------------- expressions

    Type Sema::literal(const Token &token) {
        if (token.type == TokenType::BoolLit) {
            Type result = scalarType(Scalar::Bool);
            result.values.push_back(Constant{false, token.value == "true" ? 1 : 0, 0.0});
            return result;
        }
        if (token.type == TokenType::StringLit) {
            return makeString();
        }
        if (token.type == TokenType::Float) {
            const double value = std::strtod(token.value.c_str(), nullptr);
            if (!std::isfinite(value)) {
                error(token, "floating-point literal is too large");
                return Type{};
            }
            Type result = scalarType(Scalar::F64);
            result.values.push_back(Constant{true, 0, value});
            return result;
        }
        // strtoull gives ULLONG_MAX for a value that does not fit, which is also too large
        const unsigned long long value = std::strtoull(token.value.c_str(), nullptr, 10);
        if (value > INT64_MAX) {
            error(token, "integer literal is too large");
            return Type{};
        }
        Type result = scalarType(value <= INT32_MAX ? Scalar::I32 : Scalar::I64);
        result.values.push_back(Constant{false, static_cast<long long>(value), 0.0});
        return result;
    }

    Type Sema::use(const Token &name) {
        const Symbol *symbol = symbols.lookup(name.value);
        if (symbol != nullptr) {
            return symbol->type;
        }
        if (functions.count(name.value) != 0) {  // variables and functions share one namespace
            error(name, "'" + name.value + "' is a function, not a variable");
        } else if (!functionBroken) {
            error(name, "use of undeclared identifier '" + name.value + "'");
        }
        return Type{};
    }

    Type Sema::call(const Token &name, const std::vector<Type> &arguments) {
        if (symbols.lookup(name.value) != nullptr) {  // a variable hides a function
            error(name, "called object '" + name.value + "' is not a function");
            return Type{};
        }
        if (name.value == "main") {
            error(name, "'main' cannot be called");
            return Type{};
        }
        const auto found = functions.find(name.value);
        if (found == functions.end()) {
            if (!headerBroken) {
                error(name, "call to undeclared function '" + name.value + "'");
            }
            return Type{};
        }
        const Function &callee = found->second;
        if (arguments.size() != callee.params.size()) {
            const std::size_t count = callee.params.size();
            error(name, "'" + name.value + "' expects " + std::to_string(count) +
                            (count == 1 ? " argument" : " arguments") + ", got " +
                            std::to_string(arguments.size()));
            return callee.result;
        }
        for (std::size_t i = 0; i < arguments.size(); ++i) {
            convert(arguments[i], callee.params[i], name,
                    Context{Context::Kind::Argument, name.value, i + 1});
        }
        return callee.result;
    }

    Type Sema::subscript(const Type &array, const Type &index, const Token &bracket) {
        if (!isError(index) && !isInteger(index)) {
            error(bracket, "index must be an integer, got '" + typeName(index) + "'");
        }
        if (!isError(array) && !isArray(array)) {
            error(bracket, "cannot subscript '" + typeName(array) + "'");
        }
        return element(array);
    }

    Type Sema::transpose(const Type &operand, const Token &op) {
        Type result = operand;
        if (result.kind == TypeKind::Matrix) {
            std::swap(result.rows, result.cols);
            result.values.clear();  // the values are kept row by row
        } else if (!isError(result)) {
            error(op, "cannot transpose '" + typeName(result) + "'");
            result = Type{};
        }
        return result;
    }

    Type Sema::arrayLiteral(const Token &bracket, const std::vector<Type> &elements) {
        if (elements.empty()) {
            error(bracket, "empty array literal");
            return Type{};
        }
        const Type &first = elements[0];
        Type result = first;  // the scalar, the length and the constants so far
        bool known = true;    // every element is a constant
        std::vector<Constant> values;
        for (const Type &item : elements) {
            if (isError(item)) {
                return Type{};
            }
            const bool allowed = item.kind == TypeKind::Scalar || item.kind == TypeKind::Vector;
            if (!allowed || item.kind != first.kind || hasBools(item) != hasBools(first)) {
                error(bracket, "invalid element '" + typeName(item) + "' in array literal");
                return Type{};
            }
            // every length must be compatible with every other, not only with the first
            if (!sameSize(item.cols, result.cols)) {
                Type row = first;
                row.cols = result.cols;
                error(bracket, "dimension mismatch in array literal ('" + typeName(row) +
                                   "' and '" + typeName(item) + "')");
                return Type{};
            }
            result.scalar = std::max(result.scalar, item.scalar);
            result.cols = std::max(result.cols, item.cols);
            known = known && !item.values.empty();
            if (known) {
                values.insert(values.end(), item.values.begin(), item.values.end());
            }
        }
        result.values = known ? values : std::vector<Constant>{};
        if (first.kind == TypeKind::Scalar) {
            result.kind = TypeKind::Vector;  // scalars make a vector
            result.cols = elements.size();
        } else {
            result.kind = TypeKind::Matrix;  // vectors are the rows of a matrix
            result.rows = elements.size();
        }
        return result;
    }

    Type Sema::logical(const Type &left, const Type &right, const Token &op) {
        if (isError(left) || isError(right)) {
            return Type{};
        }
        if (isBool(left) && isBool(right)) {
            return scalarType(Scalar::Bool);  // only single bools, never vectors or matrices
        }
        return invalidOperands(left, right, op);
    }

    Type Sema::logicalNot(const Type &operand, const Token &op) {
        if (isError(operand)) {
            return operand;
        }
        if (isBool(operand)) {
            return scalarType(Scalar::Bool);  // only a single bool can be negated
        }
        error(op, "invalid operand to 'not' ('" + typeName(operand) + "')");
        return Type{};
    }

    Type Sema::comparison(const Type &left, const Type &right, const Token &op) {
        if (isError(left) || isError(right)) {
            return Type{};
        }
        // only scalars and strings are compared; vectors and matrices are not
        const bool numbers = isNumber(left) && isNumber(right);
        const bool strings = left.kind == TypeKind::String && right.kind == TypeKind::String;
        const bool bools = isBool(left) && isBool(right) && op.type == TokenType::Is;
        if (numbers || strings || bools) {
            return scalarType(Scalar::Bool);
        }
        return invalidOperands(left, right, op);
    }

    Type Sema::sign(const Type &operand, const Token &op) {
        Type result = operand;
        if (isError(result)) {
            return result;
        }
        if (!hasNumbers(result)) {
            error(op, "invalid operand to unary '" + op.value + "' ('" + typeName(result) + "')");
            return Type{};
        }
        if (result.kind == TypeKind::Scalar) {
            result.scalar = widen(result.scalar);  // a vector or matrix keeps its type
        }
        if (op.value != "-") {
            return result;
        }
        for (Constant &value : result.values) {
            const Folded negated = foldNegation(value, result.scalar);
            if (negated.status != Folded::Status::Value) {
                warning(op, overflow(negated.exact, result.scalar));
                result.values.clear();
                break;
            }
            value = negated.value;
        }
        return result;
    }

    Type Sema::arithmetic(const Type &left, const Type &right, const Token &op) {
        return binary(operatorOf(op), left, right, op);
    }

    Type Sema::binary(Operator op, const Type &left, const Type &right, const Token &at) {
        if (isError(left) || isError(right)) {
            return Type{};
        }
        if (op == Operator::Add && left.kind == TypeKind::String &&
            right.kind == TypeKind::String) {
            return left;
        }
        if (!hasNumbers(left) || !hasNumbers(right)) {
            return invalidOperands(left, right, at);
        }
        const bool scalars = left.kind == TypeKind::Scalar && right.kind == TypeKind::Scalar;
        const bool elementwiseOnly =
            op == Operator::ElementMultiply || op == Operator::ElementDivide;
        const bool elementwise = elementwiseOnly || op == Operator::Add || op == Operator::Subtract;
        const bool scales = op == Operator::Multiply || op == Operator::Divide;

        Type result;
        if (scalars && !elementwiseOnly) {
            if (op == Operator::Modulo && !(isInteger(left) && isInteger(right))) {
                return invalidOperands(left, right, at);
            }
            result = left;  // two numbers
        } else if (elementwise && isArray(left) && left.kind == right.kind) {
            if (!sameShape(left, right)) {
                return dimensionMismatch(left, right, at);
            }
            result = merge(left, right);  // element by element
        } else if (scales && isArray(left) && right.kind == TypeKind::Scalar) {
            result = left;  // every element times or divided by a number
        } else if (op == Operator::Multiply && left.kind == TypeKind::Scalar && isArray(right)) {
            result = right;  // a number times every element
        } else if (op == Operator::Multiply && left.kind == TypeKind::Matrix &&
                   right.kind == TypeKind::Matrix) {
            if (!sameSize(left.cols, right.rows)) {
                return dimensionMismatch(left, right, at);
            }
            result = left;  // (r x k) * (k x c) is r x c
            result.cols = right.cols;
        } else if (op == Operator::Multiply && left.kind == TypeKind::Matrix &&
                   right.kind == TypeKind::Vector) {
            if (!sameSize(left.cols, right.cols)) {
                return dimensionMismatch(left, right, at);
            }
            result = right;  // (r x k) * (k) is a vector of r
            result.cols = left.rows;
        } else {
            return invalidOperands(left, right, at);
        }
        result.scalar = common(left.scalar, right.scalar);
        result.values.clear();

        const bool divides = op == Operator::Divide || op == Operator::Modulo;
        const bool zero =
            right.kind == TypeKind::Scalar && !right.values.empty() && isZero(right.values[0]);
        if (divides && zero) {
            warning(at, "division by zero");
        }
        if (!scalars || left.values.empty() || right.values.empty() || (divides && zero)) {
            return result;  // only arithmetic on two scalar constants is done now
        }
        const Folded folded = foldBinary(op, left.values[0], right.values[0], result.scalar);
        if (folded.status == Folded::Status::Value) {
            result.values.push_back(folded.value);
        } else if (folded.status == Folded::Status::Overflow) {
            warning(at, overflow(folded.exact, result.scalar));
        }
        return result;
    }

    Type Sema::invalidOperands(const Type &left, const Type &right, const Token &op) {
        error(op, "invalid operands to '" + op.value + "' ('" + typeName(left) + "' and '" +
                      typeName(right) + "')");
        return Type{};
    }

    Type Sema::dimensionMismatch(const Type &left, const Type &right, const Token &op) {
        error(op, "dimension mismatch in '" + op.value + "' ('" + typeName(left) + "' and '" +
                      typeName(right) + "')");
        return Type{};
    }

}  // namespace octac::semantic
