#include <stdexcept>

#include "sema.hpp"

namespace octac::semantic {

    bool Sema::emitting() const {
        return builder != nullptr && builder->active() && reporter.errorCount() == 0;
    }

    ir::Type Sema::irType(Scalar scalar) {
        switch (scalar) {
        case Scalar::Bool: return ir::Type::Bool;
        case Scalar::I16:  return ir::Type::I16;
        case Scalar::I32:  return ir::Type::I32;
        case Scalar::I64:  return ir::Type::I64;
        case Scalar::F16:  return ir::Type::F16;
        case Scalar::F32:  return ir::Type::F32;
        case Scalar::F64:  return ir::Type::F64;
        }
        return ir::Type::Void;
    }

    ir::Shape Sema::irShape(const Type &type) {
        ir::Shape shape;
        if (type.kind == TypeKind::Vector || type.kind == TypeKind::Matrix) {
            shape.elem = irType(type.scalar);
            shape.rows = static_cast<long>(type.rows);
            shape.cols = static_cast<long>(type.cols);
            shape.matrix = type.kind == TypeKind::Matrix;
        }
        return shape;
    }

    ir::Type Sema::irTypeOf(const Type &type) {
        switch (type.kind) {
        case TypeKind::Scalar: return irType(type.scalar);
        case TypeKind::String:
        case TypeKind::Vector:
        case TypeKind::Matrix: return ir::Type::Ptr;
        default:               return ir::Type::Void;
        }
    }

    ir::ValueId Sema::constantId(const Constant &value, ir::Type type) {
        if (type == ir::Type::Bool) {
            return builder->constBool(value.integer != 0);
        }
        if (type == ir::Type::F16 || type == ir::Type::F32 || type == ir::Type::F64) {
            return builder->constFloat(type, value.real ? value.number
                                                        : static_cast<double>(value.integer));
        }
        return builder->constInt(type,
                                 value.real ? static_cast<long long>(value.number) : value.integer);
    }

    ir::ValueId Sema::scalarId(const Value &value, Scalar as) {
        const ir::Type valueType = irType(value.type.scalar);
        ir::ValueId id = value.ir;
        if (value.ir == ir::kNone && value.type.values.size() == 1) {
            // a constant has no code until something uses it
            id = constantId(value.type.values[0], valueType);
        } else if (value.lvalue) {
            id = builder->load(value.ir, valueType);
        }
        if (id == ir::kNone) {
            throw std::logic_error("internal error: a scalar value has no IR");
        }
        return builder->convert(id, irType(as));
    }

    ir::ValueId Sema::stringId(const Value &value) {
        ir::ValueId id = value.ir;
        if (value.lvalue && id != ir::kNone) {
            id = builder->load(id, ir::Type::Ptr);
        }
        if (id == ir::kNone) {
            throw std::logic_error("internal error: a string value has no IR");
        }
        return id;
    }

    ir::ValueId Sema::arrayId(const Value &value) {
        if (value.ir != ir::kNone) {
            return value.ir;
        }
        if (value.type.values.empty()) {
            throw std::logic_error("internal error: an array value has no IR");
        }
        // an array of constants is written into storage when something uses it
        const ir::ValueId storage = temporary(value.type);
        const ir::Type valueType = irType(value.type.scalar);
        for (std::size_t i = 0; i < value.type.values.size(); ++i) {
            const ir::ValueId item = constantId(value.type.values[i], valueType);
            const ir::ValueId at = builder->constInt(ir::Type::I64, static_cast<long long>(i));
            builder->store(builder->element(storage, at), item);
        }
        return storage;
    }

    ir::ValueId Sema::arrayAs(const Value &value, Scalar as) {
        const ir::ValueId source = arrayId(value);
        if (value.type.scalar == as) {
            return source;
        }
        Type converted = value.type;
        converted.scalar = as;
        converted.values.clear();
        const ir::ValueId storage = temporary(converted);
        builder->convertArray(storage, source);
        return storage;
    }

    ir::ValueId Sema::temporary(const Type &type) {
        return builder->buffer(irShape(type), true);
    }

    void Sema::storeInto(ir::ValueId address, const Type &type, const Value &value) {
        if (isArray(type)) {
            builder->copy(address, arrayAs(value, type.scalar));
        } else if (type.kind == TypeKind::String) {
            builder->store(address, stringId(value));
        } else {
            builder->store(address, scalarId(value, type.scalar));
        }
    }

}  // namespace octac::semantic
