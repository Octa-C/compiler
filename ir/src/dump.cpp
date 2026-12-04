#include <sstream>
#include <string>

#include "dump.hpp"

namespace octac::ir {

    namespace {

        /// Names a value in a dump.
        std::string name(ValueId id) {
            return id == kNone ? "_" : "%" + std::to_string(id);
        }

        /// Writes a shape in a dump, such as "f32[3x4]" or "i32[5]".
        std::string shapeText(const Shape &shape) {
            if (!shape.isArray()) {
                return "-";
            }
            std::string text = typeName(shape.elem);
            text += "[";
            if (shape.matrix) {
                text += std::to_string(shape.rows) + "x";
            }
            return text + std::to_string(shape.cols) + "]";
        }

        const char *binName(BinOp op) {
            switch (op) {
            case BinOp::Add: return "add";
            case BinOp::Sub: return "sub";
            case BinOp::Mul: return "mul";
            case BinOp::Div: return "div";
            default:         return "rem";
            }
        }

        const char *cmpName(CmpOp op) {
            static const char *const names[] = {"eq", "ne", "lt", "le", "gt", "ge"};
            return names[static_cast<int>(op)];
        }

        const char *kernelName(Kernel kernel) {
            switch (kernel) {
            case Kernel::Inline:  return "inline";
            case Kernel::Blocked: return "blocked";
            case Kernel::Blas:    return "blas";
            default:              return "cuda";
            }
        }

        /// Writes the operands of an instruction.
        std::string operands(const Instruction &inst) {
            std::string text;
            for (std::size_t i = 0; i < inst.args.size(); ++i) {
                text += (i == 0 ? " " : ", ") + name(inst.args[i]);
            }
            return text;
        }

        /// Writes one instruction.
        std::string describe(const Instruction &inst) {
            std::string text;
            if (inst.result != kNone) {
                text = name(inst.result) + " = ";
            }
            switch (inst.op) {
            case Opcode::ConstInt:
                return text + "const " + typeName(inst.type) + " " + std::to_string(inst.integer);
            case Opcode::ConstFloat:
                return text + "const " + typeName(inst.type) + " " + std::to_string(inst.real);
            case Opcode::ConstString: return text + "string #" + std::to_string(inst.integer);
            case Opcode::Binary:
                return text + binName(inst.bin) + " " + typeName(inst.type) + operands(inst);
            case Opcode::Neg: return text + "neg " + typeName(inst.type) + operands(inst);
            case Opcode::Not: return text + "not" + operands(inst);
            case Opcode::Compare:
                return text + "cmp " + cmpName(inst.cmp) + " " + typeName(inst.type) +
                       operands(inst);
            case Opcode::Convert:
                return text + "convert " + typeName(inst.type) + " to " + typeName(inst.to) +
                       operands(inst);
            case Opcode::Alloca:  return text + "slot " + typeName(inst.type);
            case Opcode::Load:    return text + "load " + typeName(inst.type) + operands(inst);
            case Opcode::Store:   return text + "store" + operands(inst);
            case Opcode::Buffer:  return text + "buffer " + shapeText(inst.shape);
            case Opcode::Alias:   return text + "alias" + operands(inst);
            case Opcode::Element: return text + "element" + operands(inst);
            case Opcode::Row:     return text + "row" + operands(inst);
            case Opcode::Copy:    return text + "copy " + shapeText(inst.shape) + operands(inst);
            case Opcode::Zero:    return text + "zero " + shapeText(inst.shape) + operands(inst);
            case Opcode::ConvertArray:
                return text + "convert-array " + shapeText(inst.source) + " to " +
                       shapeText(inst.shape) + operands(inst);
            case Opcode::Elementwise:
                return text + "elementwise " + binName(inst.bin) + " " + shapeText(inst.shape) +
                       operands(inst);
            case Opcode::Scale:
                return text + "scale " + binName(inst.bin) + " " + shapeText(inst.shape) +
                       operands(inst);
            case Opcode::ArrayNeg:
                return text + "array-neg " + shapeText(inst.shape) + operands(inst);
            case Opcode::Fused: {
                std::string formula;
                for (const FusedStep &step : inst.steps) {
                    formula += " ";
                    switch (step.what) {
                    case FusedStep::Do::Input:  formula += "in" + std::to_string(step.input); break;
                    case FusedStep::Do::Binary: formula += binName(step.bin); break;
                    case FusedStep::Do::Negate: formula += "neg"; break;
                    case FusedStep::Do::Convert:
                        formula += std::string("to-") + typeName(step.to);
                        break;
                    }
                }
                return text + "fused " + shapeText(inst.shape) + operands(inst) + " :" + formula;
            }
            case Opcode::Transpose:
                return text + "transpose " + shapeText(inst.source) + operands(inst);
            case Opcode::MatMul:
                return text + "matmul " + std::to_string(inst.matmul.m) + "x" +
                       std::to_string(inst.matmul.k) + "x" + std::to_string(inst.matmul.n) + " " +
                       typeName(inst.type) + " [" + kernelName(inst.matmul.kernel) + "]" +
                       operands(inst);
            case Opcode::Call: return text + "call " + inst.text + operands(inst);
            case Opcode::Br:   return text + "br b" + std::to_string(inst.targets[0]);
            case Opcode::CondBr:
                return text + "br" + operands(inst) + ", b" + std::to_string(inst.targets[0]) +
                       ", b" + std::to_string(inst.targets[1]);
            case Opcode::Ret: return text + "ret" + operands(inst);
            }
            return text;
        }

    }  // namespace

    std::string dump(const Module &module) {
        std::ostringstream out;
        for (const Function &fn : module.functions) {
            out << "function " << fn.name << "(";
            for (std::size_t i = 0; i < fn.params.size(); ++i) {
                out << (i == 0 ? "" : ", ") << fn.params[i].name << ":"
                    << typeName(fn.params[i].type);
                if (fn.params[i].shape.isArray()) {
                    out << "<" << shapeText(fn.params[i].shape) << ">";
                }
            }
            out << ") -> " << typeName(fn.ret);
            if (fn.retShape.isArray()) {
                out << "<" << shapeText(fn.retShape) << ">";
            }
            out << "\n";
            for (const Instruction &inst : fn.frame) {
                out << "  frame " << describe(inst) << "\n";
            }
            for (const Instruction &inst : fn.setup) {
                out << "  setup " << describe(inst) << "\n";
            }
            for (std::size_t i = 0; i < fn.blocks.size(); ++i) {
                out << " b" << i << " (" << fn.blocks[i].label << "):\n";
                for (const Instruction &inst : fn.blocks[i].code) {
                    out << "    " << describe(inst) << "\n";
                }
            }
        }
        return out.str();
    }

}  // namespace octac::ir
