#include "sema.hpp"

#include <string>

namespace octac::semantic {

    using lexer::Token;

    // ---------------------------------------------------------------- declarations

    void Sema::emitVariable(const Type &type, const Token &name, const Value &value) {
        const ir::ValueId storage =
            isArray(type) ? builder->buffer(irShape(type)) : builder->slot(irTypeOf(type));
        storeInto(storage, type, value);
        symbols.setStorage(name.value, storage);
    }

    void Sema::emitAssign(const Value &target, const Token &op, const Value &value,
                          const Type &stored) {
        if (target.root != ir::kNone) {
            builder->markWritten(target.root);
        }
        if (op.value == "=") {
            storeInto(target.ir, target.type, value);
        } else {
            const Value combined = emitBinary(operatorOf(op), target, value, stored);
            storeInto(target.ir, target.type, combined);
        }
    }

    // ---------------------------------------------------------------- if

    void Sema::emitIfStart(IfContext &context) {
        context.end = builder->newBlock("endif");
    }

    void Sema::emitIfCondition(const Value &condition, IfContext &context) {
        const ir::ValueId test = scalarId(condition, Scalar::Bool);
        const ir::BlockId then = builder->newBlock("then");
        context.next = builder->newBlock("else");
        builder->condBr(test, then, context.next);
        builder->place(then);
    }

    void Sema::emitBranchEnd(IfContext &context) {
        builder->br(context.end);
        if (context.next != ir::kNone) {
            builder->place(context.next);
            context.next = ir::kNone;
        }
    }

    void Sema::emitIfEnd(const IfContext &context) {
        if (context.end != ir::kNone) {
            builder->br(context.end);
            builder->place(context.end);
        }
    }

    // ---------------------------------------------------------------- loops

    void Sema::emitUntilStart(Target &target) {
        target.kind = Target::Kind::Until;
        target.head = builder->newBlock("uhead");
        target.body = builder->newBlock("ubody");
        target.exit = builder->newBlock("uexit");
        target.latch = target.head;
        builder->br(target.head);
        builder->place(target.head);
    }

    void Sema::emitUntilCondition(const Value &condition, const Target &target) {
        // the loop runs until the condition holds
        builder->condBr(scalarId(condition, Scalar::Bool), target.exit, target.body);
        builder->place(target.body);
    }

    void Sema::emitDoStart(Target &target) {
        target.kind = Target::Kind::Do;
        target.body = builder->newBlock("dbody");
        target.latch = builder->newBlock("dcond");
        target.exit = builder->newBlock("dexit");
        builder->br(target.body);
        builder->place(target.body);
    }

    void Sema::emitDoBodyEnd(const Target &target) {
        builder->br(target.latch);
        builder->place(target.latch);
    }

    void Sema::emitDoCondition(const Value &condition, const Target &target) {
        builder->condBr(scalarId(condition, Scalar::Bool), target.exit, target.body);
        builder->place(target.exit);
    }

    void Sema::emitLoopEnd(Target &target) {
        if (target.kind == Target::Kind::Until) {
            builder->br(target.head);
            builder->place(target.exit);
        } else if (target.kind == Target::Kind::For) {
            endFor(target);
        }
    }

    void Sema::emitForBounds(const Type &type, const Value &first, const Value &last,
                             Target &target) {
        target.kind = Target::Kind::For;
        target.counting = true;
        target.first = scalarId(first, type.scalar);
        target.limit = scalarId(last, type.scalar);
    }

    void Sema::emitForElements(const Value &collection, Target &target) {
        target.kind = Target::Kind::For;
        target.counting = false;
        target.collection = arrayId(collection);
        target.collectionType = collection.type;
    }

    void Sema::beginFor(const Type &type, const Token &name) {
        Target &target = targets.back();
        target.variableType = type;
        target.variable =
            isArray(type) ? builder->buffer(irShape(type)) : builder->slot(irTypeOf(type));
        symbols.setStorage(name.value, target.variable);
        target.body = builder->newBlock("fbody");
        target.latch = builder->newBlock("flatch");
        target.exit = builder->newBlock("fexit");

        if (target.counting) {
            beginCountingFor(target);
        } else {
            beginElementFor(target);
        }
    }

    void Sema::beginCountingFor(Target &target) {
        // the counter is hidden: the loop variable gets its value at every iteration
        const ir::Type valueType = irType(target.variableType.scalar);
        target.counter = builder->slot(valueType);
        builder->store(target.counter, target.first);

        const ir::ValueId any = builder->compare(ir::CmpOp::Le, target.first, target.limit);
        builder->condBr(any, target.body, target.exit);
        builder->place(target.body);
        builder->store(target.variable, builder->load(target.counter, valueType));
    }

    void Sema::beginElementFor(Target &target) {
        const Type &type = target.variableType;
        const Type &collection = target.collectionType;
        const long count = collection.kind == TypeKind::Vector ? static_cast<long>(collection.cols)
                                                               : static_cast<long>(collection.rows);
        target.counter = builder->slot(ir::Type::I64);
        target.limit = builder->constInt(ir::Type::I64, count - 1);
        builder->store(target.counter, builder->constInt(ir::Type::I64, 0));
        builder->br(target.body);
        builder->place(target.body);

        const ir::ValueId index = builder->load(target.counter, ir::Type::I64);
        if (collection.kind == TypeKind::Vector) {
            const ir::ValueId item = builder->load(builder->element(target.collection, index),
                                                   irType(collection.scalar));
            builder->store(target.variable, builder->convert(item, irType(type.scalar)));
        } else {
            const ir::ValueId row = builder->row(target.collection, index);
            if (collection.scalar == type.scalar) {
                builder->copy(target.variable, row);
            } else {
                builder->convertArray(target.variable, row);
            }
        }
    }

    void Sema::endFor(Target &target) {
        builder->br(target.latch);
        builder->place(target.latch);
        const ir::Type valueType =
            target.counting ? irType(target.variableType.scalar) : ir::Type::I64;
        const ir::ValueId now = builder->load(target.counter, valueType);
        const ir::ValueId done = builder->compare(ir::CmpOp::Eq, now, target.limit);
        const ir::BlockId step = builder->newBlock("fstep");
        builder->condBr(done, target.exit, step);
        builder->place(step);
        // the last value is tested before the counter moves, so a bound at the top of the type
        // does not wrap around
        builder->store(target.counter,
                       builder->binary(ir::BinOp::Add, now, builder->constInt(valueType, 1)));
        builder->br(target.body);
        builder->place(target.exit);
    }

    // ---------------------------------------------------------------- caseof and jumps

    void Sema::emitCaseofStart(const Value &subject, Caseof &caseof, Target &target) {
        // the labels are compared with the value in the widest type of its kind
        if (subject.type.kind == TypeKind::String) {
            caseof.value = stringId(subject);
        } else if (isBool(subject.type)) {
            caseof.value = scalarId(subject, Scalar::Bool);
        } else if (isFloat(subject.type.scalar)) {
            caseof.value = scalarId(subject, Scalar::F64);
        } else {
            caseof.value = scalarId(subject, Scalar::I64);
        }
        target.exit = builder->newBlock("caseend");
    }

    void Sema::emitCaseTest(const std::string &text, const Constant &value, Caseof &caseof) {
        const Type &subject = caseof.subject;
        ir::ValueId same = ir::kNone;

        if (subject.kind == TypeKind::String) {
            const ir::ValueId label = builder->constString(text.substr(1, text.size() - 2));
            const ir::ValueId order =
                builder->call("octac_str_compare", ir::Type::I32, {caseof.value, label});
            same = builder->compare(ir::CmpOp::Eq, order, builder->constInt(ir::Type::I32, 0));
        } else {
            ir::Type compared = ir::Type::I64;
            if (isBool(subject)) {
                compared = ir::Type::Bool;
            } else if (isFloat(subject.scalar)) {
                compared = ir::Type::F64;
            }
            same = builder->compare(ir::CmpOp::Eq, caseof.value, constantId(value, compared));
        }

        // the test jumps to the arm when the label matches, and to the next test otherwise
        const ir::BlockId arm = builder->newBlock("arm");
        caseof.next = builder->newBlock("test");
        builder->condBr(same, arm, caseof.next);
        builder->place(arm);
    }

    void Sema::emitCaseEnd(const Target &target, Caseof &caseof) {
        builder->br(target.exit);
        if (caseof.next != ir::kNone) {
            builder->place(caseof.next);
            caseof.next = ir::kNone;
        }
    }

    void Sema::emitCaseofEnd(const Target &target) {
        builder->br(target.exit);
        builder->place(target.exit);
    }

    void Sema::emitJump(ir::BlockId target) {
        builder->br(target);
    }

}  // namespace octac::semantic
