#include "type.hpp"

namespace octac::semantic {

    Scalar scalarFromName(const std::string &name) {
        if (name == "i16") {
            return Scalar::I16;
        }
        if (name == "i32") {
            return Scalar::I32;
        }
        if (name == "i64") {
            return Scalar::I64;
        }
        if (name == "f16") {
            return Scalar::F16;
        }
        if (name == "f32") {
            return Scalar::F32;
        }
        if (name == "f64") {
            return Scalar::F64;
        }
        return Scalar::Bool;
    }

}  // namespace octac::semantic
