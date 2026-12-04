#include "sema.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace octac::semantic {

    using lexer::Token;
    using lexer::TokenType;

    namespace {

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

    // ---------------------------------------------------------------- names and literals

    Value Sema::literal(const Token &token) {
        Value result;
        if (token.type == TokenType::BoolLit) {
            result.type = scalarType(Scalar::Bool);
            result.type.values.push_back(Constant{false, token.value == "true" ? 1 : 0, 0.0});
            return result;
        }
        if (token.type == TokenType::StringLit) {
            result.type = makeString();
            if (emitting()) {
                result.ir = emitString(token);
            }
            return result;
        }
        if (token.type == TokenType::Float) {
            const double value = std::strtod(token.value.c_str(), nullptr);
            if (!std::isfinite(value)) {
                error(token, "floating-point literal is too large");
                return Value{};
            }
            result.type = scalarType(Scalar::F64);
            result.type.values.push_back(Constant{true, 0, value});
            return result;
        }
        // strtoull gives ULLONG_MAX for a value that does not fit, which is also too large
        const unsigned long long value = std::strtoull(token.value.c_str(), nullptr, 10);
        if (value > INT64_MAX) {
            error(token, "integer literal is too large");
            return Value{};
        }
        result.type = scalarType(value <= INT32_MAX ? Scalar::I32 : Scalar::I64);
        result.type.values.push_back(Constant{false, static_cast<long long>(value), 0.0});
        return result;
    }

    Value Sema::use(const Token &name) {
        const Symbol *symbol = symbols.lookup(name.value);
        if (symbol != nullptr) {
            Value result;
            result.type = symbol->type;
            result.ir = symbol->storage;
            result.root = symbol->storage;
            result.lvalue = !isArray(symbol->type) && symbol->storage != ir::kNone;
            return result;
        }
        if (functions.count(name.value) != 0) {  // variables and functions share one namespace
            error(name, "'" + name.value + "' is a function, not a variable");
        } else if (!functionBroken) {
            error(name, "use of undeclared identifier '" + name.value + "'");
        }
        return Value{};
    }

    Value Sema::group(const Value &value) {
        Value result = value;
        result.grouped = true;
        return result;
    }

    std::optional<Type> Sema::literalType(const Token &bracket,
                                          const std::vector<Value> &elements) {
        if (elements.empty()) {
            error(bracket, "empty array literal");
            return std::nullopt;
        }
        const Type &first = elements[0].type;
        Type result = first;  // the scalar, the length and the constants so far
        bool known = true;    // every element is a constant
        std::vector<Constant> values;
        for (const Value &entry : elements) {
            const Type &item = entry.type;
            if (isError(item)) {
                return std::nullopt;
            }
            const bool allowed = item.kind == TypeKind::Scalar || item.kind == TypeKind::Vector;
            if (!allowed || item.kind != first.kind || hasBools(item) != hasBools(first)) {
                error(bracket, "invalid element '" + typeName(item) + "' in array literal");
                return std::nullopt;
            }
            // every length must be compatible with every other, not only with the first
            if (!sameSize(item.cols, result.cols)) {
                Type row = first;
                row.cols = result.cols;
                error(bracket, "dimension mismatch in array literal ('" + typeName(row) +
                                   "' and '" + typeName(item) + "')");
                return std::nullopt;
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

    Value Sema::arrayLiteral(const Token &bracket, const std::vector<Value> &elements) {
        const std::optional<Type> type = literalType(bracket, elements);
        if (!type) {
            return Value{};
        }
        Value value;
        value.type = *type;

        // a literal of constants has no code until something uses it
        if (emitting() && value.type.values.empty()) {
            value.ir = emitArrayLiteral(value.type, elements);
        }
        return value;
    }

    // ---------------------------------------------------------------- calls and indexing

    const Function *Sema::callee(const Token &name) {
        if (symbols.lookup(name.value) != nullptr) {  // a variable hides a function
            error(name, "called object '" + name.value + "' is not a function");
            return nullptr;
        }
        if (name.value == "main") {
            error(name, "'main' cannot be called");
            return nullptr;
        }
        const auto found = functions.find(name.value);
        if (found == functions.end()) {
            if (!headerBroken) {
                error(name, "call to undeclared function '" + name.value + "'");
            }
            return nullptr;
        }
        return &found->second;
    }

    void Sema::checkArguments(const Token &name, const Function &function,
                              const std::vector<Value> &arguments) {
        const std::size_t count = function.params.size();
        if (arguments.size() != count) {
            error(name, "'" + name.value + "' expects " + std::to_string(count) +
                            (count == 1 ? " argument" : " arguments") + ", got " +
                            std::to_string(arguments.size()));
            return;
        }
        for (std::size_t i = 0; i < count; ++i) {
            convert(arguments[i].type, function.params[i], name,
                    Context{Context::Kind::Argument, name.value, i + 1});
        }
    }

    Value Sema::call(const Token &name, const std::vector<Value> &arguments) {
        const Function *found = callee(name);
        if (found == nullptr) {
            return Value{};
        }
        Value result;
        result.type = found->result;
        checkArguments(name, *found, arguments);

        if (emitting() && arguments.size() == found->params.size() && !isError(found->result)) {
            result.ir = emitCall(name, *found, arguments);
        }
        return result;
    }

    Value Sema::subscript(const Value &array, const Value &index, const Token &bracket) {
        if (!isError(index.type) && !isInteger(index.type)) {
            error(bracket, "index must be an integer, got '" + typeName(index.type) + "'");
        }
        if (!isError(array.type) && !isArray(array.type)) {
            error(bracket, "cannot subscript '" + typeName(array.type) + "'");
        }
        Value result;
        result.type = element(array.type);
        result.root = array.root;
        if (emitting() && !isError(result.type) && isInteger(index.type)) {
            emitSubscript(array, index, result);
        }
        return result;
    }

    Value Sema::transpose(const Value &operand, const Token &op) {
        Value result;
        result.type = operand.type;
        if (result.type.kind == TypeKind::Matrix) {
            std::swap(result.type.rows, result.type.cols);
            result.type.values.clear();  // the values are kept row by row
        } else if (!isError(result.type)) {
            error(op, "cannot transpose '" + typeName(result.type) + "'");
            result.type = Type{};
        }
        if (emitting() && !isError(result.type)) {
            result.ir = emitTranspose(operand, result.type);
        }
        return result;
    }

    // ---------------------------------------------------------------- logic and comparison

    Value Sema::logical(const Value &left, const Value &right, const Token &op) {
        Value result;
        if (isError(left.type) || isError(right.type)) {
            result.type = Type{};
        } else if (isBool(left.type) && isBool(right.type)) {
            result.type = scalarType(Scalar::Bool);  // only single bools, never vectors or matrices
        } else {
            result.type = invalidOperands(left.type, right.type, op);
        }
        if (!logicals.empty()) {
            const LogicalContext context = logicals.back();
            logicals.pop_back();
            if (emitting() && context.slot != ir::kNone && !isError(result.type)) {
                result.ir = emitLogical(context, right);
            }
        }
        return result;
    }

    void Sema::beginLogical(const Value &left, const Token &op) {
        LogicalContext context;
        if (emitting() && isBool(left.type)) {
            context = emitShortCircuit(left, op);
        }
        logicals.push_back(context);
    }

    Value Sema::logicalNot(const Value &operand, const Token &op) {
        Value result;
        if (isError(operand.type)) {
            return result;
        }
        if (!isBool(operand.type)) {
            error(op, "invalid operand to 'not' ('" + typeName(operand.type) + "')");
            return result;
        }
        result.type = scalarType(Scalar::Bool);  // only a single bool can be negated
        if (emitting()) {
            result.ir = emitNot(operand);
        }
        return result;
    }

    Value Sema::comparison(const Value &left, const Value &right, const Token &op, bool negated) {
        Value result;
        if (isError(left.type) || isError(right.type)) {
            return result;
        }
        // only scalars and strings are compared; vectors and matrices are not
        const bool numbers = isNumber(left.type) && isNumber(right.type);
        const bool strings =
            left.type.kind == TypeKind::String && right.type.kind == TypeKind::String;
        const bool bools = isBool(left.type) && isBool(right.type) && op.type == TokenType::Is;
        if (!numbers && !strings && !bools) {
            invalidOperands(left.type, right.type, op);
            return result;
        }
        result.type = scalarType(Scalar::Bool);

        if (emitting()) {
            result.ir = emitComparison(left, right, op, negated);
        }
        return result;
    }

    // ---------------------------------------------------------------- arithmetic

    Value Sema::sign(const Value &operand, const Token &op) {
        Value result;
        result.type = operand.type;
        if (isError(result.type)) {
            return result;
        }
        if (!hasNumbers(result.type)) {
            error(op,
                  "invalid operand to unary '" + op.value + "' ('" + typeName(result.type) + "')");
            return Value{};
        }
        if (result.type.kind == TypeKind::Scalar) {
            result.type.scalar = widen(result.type.scalar);  // a vector or matrix keeps its type
        }
        if (op.value == "-") {
            for (Constant &value : result.type.values) {
                const Folded negated = foldNegation(value, result.type.scalar);
                if (negated.status != Folded::Status::Value) {
                    warning(op, overflow(negated.exact, result.type.scalar));
                    result.type.values.clear();
                    break;
                }
                value = negated.value;
            }
        }
        if (!result.type.values.empty() || !emitting()) {
            return result;  // a constant has no code until something uses it
        }
        result.ir = emitSign(operand, result.type, op.value == "-");
        return result;
    }

    Value Sema::arithmetic(const Value &left, const Value &right, const Token &op) {
        const Operator which = operatorOf(op);
        Value result;
        result.type = binary(which, left.type, right.type, op);
        if (isError(result.type) || !result.type.values.empty() || !emitting()) {
            return result;  // a constant has no code until something uses it
        }
        return emitBinary(which, left, right, result.type);
    }

    Type Sema::binary(Operator op, const Type &left, const Type &right, const Token &at) {
        if (isError(left) || isError(right)) {
            return Type{};
        }
        if (op == Operator::Add && left.kind == TypeKind::String &&
            right.kind == TypeKind::String) {
            return left;
        }
        const Type result = operandsResult(op, left, right, at);
        if (isError(result)) {
            return result;
        }
        return fold(op, left, right, result, at);
    }

    Type Sema::operandsResult(Operator op, const Type &left, const Type &right, const Token &at) {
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
        return result;
    }

    Type Sema::fold(Operator op, const Type &left, const Type &right, Type result,
                    const Token &at) {
        const bool scalars = left.kind == TypeKind::Scalar && right.kind == TypeKind::Scalar;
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
