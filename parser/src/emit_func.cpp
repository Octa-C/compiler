#include "sema.hpp"

#include <vector>

namespace octac::semantic {

    using lexer::Token;

    void Sema::emitFunctionStart(const Token &name, const Type &result) {
        // no function is open yet, so emitting() does not apply
        if (builder == nullptr || reporter.errorCount() != 0) {
            return;
        }
        builder->beginFunction(name.value, irTypeOf(result), irShape(result));

        for (const PendingParam &param : pending) {
            const ir::ValueId storage =
                builder->addParam(param.name.value, irTypeOf(param.type), irShape(param.type));
            symbols.setStorage(param.name.value, storage);
        }
        builder->startBody();
    }

    void Sema::emitZeroReturn() {
        if (isArray(returnType)) {
            builder->zero(builder->resultArray());
        } else if (returnType.kind == TypeKind::String) {
            builder->store(builder->resultSlot(), builder->constString(""));
        } else {
            builder->store(builder->resultSlot(),
                           constantId(Constant{false, 0, 0.0}, irType(returnType.scalar)));
        }
        builder->br(builder->exitBlock());
    }

    void Sema::emitFunctionEnd() {
        // a path that reaches the end returns the zero value of the return type
        if (builder->open()) {
            emitZeroReturn();
        }
        builder->endFunction();
    }

    void Sema::emitReturn(const Value &value) {
        if (isArray(returnType)) {
            storeInto(builder->resultArray(), returnType, value);
        } else {
            storeInto(builder->resultSlot(), returnType, value);
        }
        builder->br(builder->exitBlock());
    }

}  // namespace octac::semantic
