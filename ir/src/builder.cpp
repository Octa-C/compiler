#include "builder.hpp"

#include <cassert>
#include <utility>

namespace octac::ir {

    Builder::Builder(Module &target) : module(target) {
    }

    ValueId Builder::newValue(Type type, const Shape &shape) {
        fn->values.push_back(ValueInfo{type, shape});
        return static_cast<ValueId>(fn->values.size() - 1);
    }

    Instruction &Builder::emit(Opcode op, Type type) {
        if (cur == kNone || fn->blocks[static_cast<std::size_t>(cur)].terminated) {
            place(newBlock("dead"));
        }
        Block &block = fn->blocks[static_cast<std::size_t>(cur)];
        block.code.emplace_back();
        Instruction &inst = block.code.back();
        inst.op = op;
        inst.type = type;
        if (op == Opcode::Br || op == Opcode::CondBr || op == Opcode::Ret) {
            block.terminated = true;
        }
        return inst;
    }

    Instruction &Builder::frame(Opcode op, Type type) {
        fn->frame.emplace_back();
        Instruction &inst = fn->frame.back();
        inst.op = op;
        inst.type = type;
        return inst;
    }

    void Builder::beginFunction(const std::string &name, Type ret, const Shape &retShape) {
        module.functions.emplace_back();
        fn = &module.functions.back();
        fn->name = name;
        fn->ret = retShape.isArray() ? Type::Void : ret;
        fn->retShape = retShape;
        cur = kNone;
        slotOfResult = kNone;
        exit = kNone;
        if (retShape.isArray()) {
            fn->resultArg = newValue(Type::Ptr, retShape);
        }
    }

    ValueId Builder::addParam(const std::string &name, Type type, const Shape &shape) {
        Param param;
        param.name = name;
        param.type = type;
        param.shape = shape;
        param.incoming = newValue(type, shape);
        if (shape.isArray()) {
            param.storage = newValue(Type::Ptr, shape);
        } else {
            param.storage = slot(type);
            Instruction store;
            store.op = Opcode::Store;
            store.type = type;
            store.args = {param.storage, param.incoming};
            fn->setup.push_back(store);
        }
        const ValueId storage = param.storage;
        fn->params.push_back(std::move(param));
        return storage;
    }

    void Builder::startBody() {
        place(newBlock("body"));
        exit = newBlock("exit");
        if (fn->ret != Type::Void) {
            slotOfResult = slot(fn->ret);
        }
    }

    void Builder::endFunction() {
        place(exit);
        if (fn->ret == Type::Void) {
            ret();
        } else {
            ret(load(slotOfResult, fn->ret));
        }
        // a parameter that is written is copied, and one that is only read is shared
        for (const Param &param : fn->params) {
            if (!param.shape.isArray()) {
                continue;
            }
            Instruction inst;
            if (param.written) {
                Instruction made;
                made.op = Opcode::Buffer;
                made.type = Type::Ptr;
                made.shape = param.shape;
                made.result = param.storage;
                fn->frame.push_back(made);
                inst.op = Opcode::Copy;
                inst.args = {param.storage, param.incoming};
                inst.shape = param.shape;
            } else {
                inst.op = Opcode::Alias;
                inst.result = param.storage;
                inst.args = {param.incoming};
                inst.shape = param.shape;
            }
            fn->setup.push_back(inst);
        }
        fn = nullptr;
        cur = kNone;
    }

    bool Builder::active() const {
        return fn != nullptr;
    }

    Function &Builder::function() {
        return *fn;
    }

    ValueId Builder::resultSlot() const {
        return slotOfResult;
    }

    ValueId Builder::resultArray() const {
        return fn->resultArg;
    }

    BlockId Builder::exitBlock() const {
        return exit;
    }

    void Builder::markWritten(ValueId storage) {
        for (Param &param : fn->params) {
            if (param.storage == storage) {
                param.written = true;
            }
        }
    }

    BlockId Builder::newBlock(const std::string &hint) {
        Block block;
        block.label = hint + std::to_string(fn->blocks.size());
        fn->blocks.push_back(std::move(block));
        return static_cast<BlockId>(fn->blocks.size() - 1);
    }

    void Builder::place(BlockId block) {
        cur = block;
    }

    BlockId Builder::current() const {
        return cur;
    }

    bool Builder::open() const {
        return cur != kNone && !fn->blocks[static_cast<std::size_t>(cur)].terminated;
    }

    void Builder::br(BlockId target) {
        if (!open()) {
            return;
        }
        emit(Opcode::Br, Type::Void).targets[0] = target;
    }

    void Builder::condBr(ValueId condition, BlockId whenTrue, BlockId whenFalse) {
        Instruction &inst = emit(Opcode::CondBr, Type::Void);
        inst.args = {condition};
        inst.targets = {whenTrue, whenFalse};
    }

    void Builder::ret(ValueId value) {
        Instruction &inst = emit(Opcode::Ret, Type::Void);
        if (value != kNone) {
            inst.args = {value};
            inst.type = typeOf(value);
        }
    }

    ValueId Builder::constInt(Type type, long long value) {
        const ValueId id = newValue(type);
        Instruction &inst = emit(Opcode::ConstInt, type);
        inst.result = id;
        inst.integer = value;
        return id;
    }

    ValueId Builder::constFloat(Type type, double value) {
        const ValueId id = newValue(type);
        Instruction &inst = emit(Opcode::ConstFloat, type);
        inst.result = id;
        inst.real = value;
        return id;
    }

    ValueId Builder::constBool(bool value) {
        const ValueId id = newValue(Type::Bool);
        Instruction &inst = emit(Opcode::ConstInt, Type::Bool);
        inst.result = id;
        inst.integer = value ? 1 : 0;
        return id;
    }

    ValueId Builder::constString(const std::string &text) {
        module.strings.push_back(text);
        const ValueId id = newValue(Type::Ptr);
        Instruction &inst = emit(Opcode::ConstString, Type::Ptr);
        inst.result = id;
        inst.integer = static_cast<long long>(module.strings.size() - 1);
        return id;
    }

    ValueId Builder::binary(BinOp op, ValueId left, ValueId right) {
        const Type type = typeOf(left);
        const ValueId id = newValue(type);
        Instruction &inst = emit(Opcode::Binary, type);
        inst.result = id;
        inst.bin = op;
        inst.args = {left, right};
        return id;
    }

    ValueId Builder::negate(ValueId value) {
        const Type type = typeOf(value);
        const ValueId id = newValue(type);
        Instruction &inst = emit(Opcode::Neg, type);
        inst.result = id;
        inst.args = {value};
        return id;
    }

    ValueId Builder::logicalNot(ValueId value) {
        const ValueId id = newValue(Type::Bool);
        Instruction &inst = emit(Opcode::Not, Type::Bool);
        inst.result = id;
        inst.args = {value};
        return id;
    }

    ValueId Builder::compare(CmpOp op, ValueId left, ValueId right) {
        const ValueId id = newValue(Type::Bool);
        Instruction &inst = emit(Opcode::Compare, typeOf(left));
        inst.result = id;
        inst.cmp = op;
        inst.args = {left, right};
        return id;
    }

    ValueId Builder::convert(ValueId value, Type to) {
        const Type from = typeOf(value);
        if (from == to) {
            return value;
        }
        const ValueId id = newValue(to);
        Instruction &inst = emit(Opcode::Convert, from);
        inst.result = id;
        inst.to = to;
        inst.args = {value};
        return id;
    }

    ValueId Builder::slot(Type type) {
        const ValueId id = newValue(Type::Ptr);
        Instruction &inst = frame(Opcode::Alloca, type);
        inst.result = id;
        return id;
    }

    ValueId Builder::load(ValueId address, Type type) {
        const ValueId id = newValue(type);
        Instruction &inst = emit(Opcode::Load, type);
        inst.result = id;
        inst.args = {address};
        return id;
    }

    void Builder::store(ValueId address, ValueId value) {
        Instruction &inst = emit(Opcode::Store, typeOf(value));
        inst.args = {address, value};
    }

    ValueId Builder::buffer(const Shape &shape, bool temporary) {
        const ValueId id = newValue(Type::Ptr, shape);
        Instruction &inst = frame(Opcode::Buffer, Type::Ptr);
        inst.result = id;
        inst.shape = shape;
        inst.integer = temporary ? 1 : 0;
        return id;
    }

    ValueId Builder::element(ValueId array, ValueId index) {
        const ValueId id = newValue(Type::Ptr);
        Instruction &inst = emit(Opcode::Element, shapeOf(array).elem);
        inst.result = id;
        inst.args = {array, index};
        inst.shape = shapeOf(array);
        return id;
    }

    ValueId Builder::row(ValueId matrix, ValueId index) {
        const Shape whole = shapeOf(matrix);
        Shape part;
        part.elem = whole.elem;
        part.cols = whole.cols;
        const ValueId id = newValue(Type::Ptr, part);
        Instruction &inst = emit(Opcode::Row, whole.elem);
        inst.result = id;
        inst.args = {matrix, index};
        inst.shape = whole;
        return id;
    }

    void Builder::copy(ValueId destination, ValueId source) {
        Instruction &inst = emit(Opcode::Copy, Type::Void);
        inst.args = {destination, source};
        inst.shape = shapeOf(destination);
    }

    void Builder::zero(ValueId destination) {
        Instruction &inst = emit(Opcode::Zero, Type::Void);
        inst.args = {destination};
        inst.shape = shapeOf(destination);
    }

    void Builder::convertArray(ValueId destination, ValueId source) {
        Instruction &inst = emit(Opcode::ConvertArray, Type::Void);
        inst.args = {destination, source};
        inst.shape = shapeOf(destination);
        inst.source = shapeOf(source);
    }

    void Builder::elementwise(BinOp op, ValueId destination, ValueId left, ValueId right) {
        Instruction &inst = emit(Opcode::Elementwise, shapeOf(destination).elem);
        inst.bin = op;
        inst.args = {destination, left, right};
        inst.shape = shapeOf(destination);
    }

    void Builder::scale(BinOp op, ValueId destination, ValueId array, ValueId scalar) {
        Instruction &inst = emit(Opcode::Scale, shapeOf(destination).elem);
        inst.bin = op;
        inst.args = {destination, array, scalar};
        inst.shape = shapeOf(destination);
    }

    void Builder::arrayNegate(ValueId destination, ValueId array) {
        Instruction &inst = emit(Opcode::ArrayNeg, shapeOf(destination).elem);
        inst.args = {destination, array};
        inst.shape = shapeOf(destination);
    }

    void Builder::transpose(ValueId destination, ValueId source) {
        Instruction &inst = emit(Opcode::Transpose, shapeOf(destination).elem);
        inst.args = {destination, source};
        inst.shape = shapeOf(destination);
        inst.source = shapeOf(source);
    }

    void Builder::matmul(ValueId destination, ValueId left, ValueId right, bool leftGrouped,
                         bool rightGrouped) {
        const Shape &a = shapeOf(left);
        const Shape &b = shapeOf(right);
        Instruction &inst = emit(Opcode::MatMul, shapeOf(destination).elem);
        inst.args = {destination, left, right};
        inst.shape = shapeOf(destination);
        inst.matmul.m = a.rows;
        inst.matmul.k = a.cols;
        inst.matmul.n = b.matrix ? b.cols : 1;
        inst.matmul.leftGrouped = leftGrouped;
        inst.matmul.rightGrouped = rightGrouped;
    }

    ValueId Builder::call(const std::string &callee, Type ret, const std::vector<ValueId> &args) {
        ValueId id = kNone;
        if (ret != Type::Void) {
            id = newValue(ret);
        }
        Instruction &inst = emit(Opcode::Call, ret);
        inst.result = id;
        inst.text = callee;
        inst.args = args;
        return id;
    }

    const ValueInfo &Builder::info(ValueId value) const {
        return fn->values[static_cast<std::size_t>(value)];
    }

    Type Builder::typeOf(ValueId value) const {
        return info(value).type;
    }

    const Shape &Builder::shapeOf(ValueId value) const {
        return info(value).shape;
    }

}  // namespace octac::ir
