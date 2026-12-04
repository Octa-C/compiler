#include "sema.hpp"

#include <string>
#include <vector>

namespace octac::semantic {

    using lexer::Token;
    using lexer::TokenType;

    namespace {

        /**
         * @brief Gives the IR operator of an arithmetic operator.
         */
        ir::BinOp binOp(Operator op) {
            switch (op) {
            case Operator::Add:             return ir::BinOp::Add;
            case Operator::Subtract:        return ir::BinOp::Sub;
            case Operator::Multiply:
            case Operator::ElementMultiply: return ir::BinOp::Mul;
            case Operator::Divide:
            case Operator::ElementDivide:   return ir::BinOp::Div;
            case Operator::Modulo:          return ir::BinOp::Rem;
            }
            return ir::BinOp::Add;
        }

    }  // namespace

    ir::ValueId Sema::emitString(const Token &token) {
        // the token still has its quotes
        return builder->constString(token.value.substr(1, token.value.size() - 2));
    }

    ir::ValueId Sema::emitCall(const Token &name, const Function &function,
                               const std::vector<Value> &arguments) {
        std::vector<ir::ValueId> ids;
        ir::ValueId destination = ir::kNone;
        if (isArray(function.result)) {
            destination = temporary(function.result);
            ids.push_back(destination);
        }

        for (std::size_t i = 0; i < arguments.size(); ++i) {
            const Type &parameter = function.params[i];
            if (isArray(parameter)) {
                ids.push_back(arrayAs(arguments[i], parameter.scalar));
            } else if (parameter.kind == TypeKind::String) {
                ids.push_back(stringId(arguments[i]));
            } else {
                ids.push_back(scalarId(arguments[i], parameter.scalar));
            }
        }

        const std::string symbol = "octac." + name.value;
        if (isArray(function.result)) {
            builder->call(symbol, ir::Type::Void, ids);
            return destination;
        }
        return builder->call(symbol, irTypeOf(function.result), ids);
    }

    void Sema::emitSubscript(const Value &array, const Value &index, Value &result) {
        const ir::ValueId base = arrayId(array);
        const ir::ValueId at = scalarId(index, Scalar::I64);
        if (array.type.kind == TypeKind::Vector) {
            result.ir = builder->element(base, at);
            result.lvalue = true;
        } else {
            result.ir = builder->row(base, at);
        }
    }

    ir::ValueId Sema::emitTranspose(const Value &operand, const Type &result) {
        const ir::ValueId destination = temporary(result);
        builder->transpose(destination, arrayId(operand));
        return destination;
    }

    ir::ValueId Sema::emitArrayLiteral(const Type &type, const std::vector<Value> &elements) {
        const ir::ValueId storage = temporary(type);

        // the type of one element: a scalar of a vector, or a row of a matrix
        Type each = scalarType(type.scalar);
        if (type.kind == TypeKind::Matrix) {
            each.kind = TypeKind::Vector;
            each.cols = type.cols;
            each.values.clear();
        }

        for (std::size_t i = 0; i < elements.size(); ++i) {
            const ir::ValueId at = builder->constInt(ir::Type::I64, static_cast<long long>(i));
            const ir::ValueId address = type.kind == TypeKind::Vector
                                            ? builder->element(storage, at)
                                            : builder->row(storage, at);
            storeInto(address, each, elements[i]);
        }
        return storage;
    }

    Sema::LogicalContext Sema::emitShortCircuit(const Value &left, const Token &op) {
        // the right operand runs only when the left one does not decide the result
        LogicalContext context;
        context.slot = builder->slot(ir::Type::Bool);
        const ir::ValueId decided = scalarId(left, Scalar::Bool);
        builder->store(context.slot, decided);

        const ir::BlockId right = builder->newBlock("rhs");
        context.join = builder->newBlock("join");
        if (op.type == TokenType::Or) {
            builder->condBr(decided, context.join, right);
        } else {
            builder->condBr(decided, right, context.join);
        }
        builder->place(right);
        return context;
    }

    ir::ValueId Sema::emitLogical(const LogicalContext &context, const Value &right) {
        builder->store(context.slot, scalarId(right, Scalar::Bool));
        builder->br(context.join);
        builder->place(context.join);
        return builder->load(context.slot, ir::Type::Bool);
    }

    ir::ValueId Sema::emitNot(const Value &operand) {
        return builder->logicalNot(scalarId(operand, Scalar::Bool));
    }

    ir::ValueId Sema::emitComparison(const Value &left, const Value &right, const Token &op,
                                     bool negated) {
        ir::CmpOp which = ir::CmpOp::Eq;
        switch (op.type) {
        case TokenType::Less:      which = ir::CmpOp::Lt; break;
        case TokenType::Greater:   which = ir::CmpOp::Gt; break;
        case TokenType::LessEq:    which = ir::CmpOp::Le; break;
        case TokenType::GreaterEq: which = ir::CmpOp::Ge; break;
        default:                   which = negated ? ir::CmpOp::Ne : ir::CmpOp::Eq; break;
        }

        if (left.type.kind == TypeKind::String) {
            const ir::ValueId order = builder->call("octac_str_compare", ir::Type::I32,
                                                    {stringId(left), stringId(right)});
            return builder->compare(which, order, builder->constInt(ir::Type::I32, 0));
        }
        const Scalar compared = isBool(left.type)
                                    ? Scalar::Bool
                                    : semantic::common(left.type.scalar, right.type.scalar);
        return builder->compare(which, scalarId(left, compared), scalarId(right, compared));
    }

    ir::ValueId Sema::emitSign(const Value &operand, const Type &result, bool negate) {
        if (isArray(result)) {
            const ir::ValueId source = arrayAs(operand, result.scalar);
            if (!negate) {
                return source;
            }
            const ir::ValueId destination = temporary(result);
            builder->arrayNegate(destination, source);
            return destination;
        }
        const ir::ValueId value = scalarId(operand, result.scalar);
        return negate ? builder->negate(value) : value;
    }

    Value Sema::emitBinary(Operator op, const Value &left, const Value &right, const Type &result) {
        Value out;
        out.type = result;
        out.type.values.clear();
        const ir::BinOp bin = binOp(op);
        const bool scalars =
            left.type.kind == TypeKind::Scalar && right.type.kind == TypeKind::Scalar;
        if (left.type.kind == TypeKind::String) {
            out.ir =
                builder->call("octac_str_concat", ir::Type::Ptr, {stringId(left), stringId(right)});
        } else if (scalars) {
            out.ir =
                builder->binary(bin, scalarId(left, result.scalar), scalarId(right, result.scalar));
        } else if (isArray(left.type) && isArray(right.type)) {
            const ir::ValueId a = arrayAs(left, result.scalar);
            const ir::ValueId b = arrayAs(right, result.scalar);
            out.ir = temporary(result);
            if (op == Operator::Multiply) {
                builder->matmul(out.ir, a, b, left.grouped, right.grouped);
            } else {
                builder->elementwise(bin, out.ir, a, b);
            }
        } else {
            const Value &array = isArray(left.type) ? left : right;
            const Value &scalar = isArray(left.type) ? right : left;
            const ir::ValueId a = arrayAs(array, result.scalar);
            const ir::ValueId s = scalarId(scalar, result.scalar);
            out.ir = temporary(result);
            builder->scale(bin, out.ir, a, s);
        }
        return out;
    }

}  // namespace octac::semantic
