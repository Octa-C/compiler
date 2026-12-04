#include "ir.hpp"

namespace octac::ir {

    bool isFloat(Type type) {
        return type == Type::F16 || type == Type::F32 || type == Type::F64;
    }

    bool isInteger(Type type) {
        return type == Type::I16 || type == Type::I32 || type == Type::I64;
    }

    std::size_t sizeOf(Type type) {
        switch (type) {
        case Type::Bool: return 1;
        case Type::I16:
        case Type::F16:  return 2;
        case Type::I32:
        case Type::F32:  return 4;
        case Type::I64:
        case Type::F64:
        case Type::Ptr:  return 8;
        default:         return 0;
        }
    }

    const char *typeName(Type type) {
        switch (type) {
        case Type::Bool: return "bool";
        case Type::I16:  return "i16";
        case Type::I32:  return "i32";
        case Type::I64:  return "i64";
        case Type::F16:  return "f16";
        case Type::F32:  return "f32";
        case Type::F64:  return "f64";
        case Type::Ptr:  return "ptr";
        default:         return "void";
        }
    }

}  // namespace octac::ir
