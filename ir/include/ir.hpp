#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace octac::ir {

    /**
     * @brief The machine types a value of the IR can have.
     */
    enum class Type {
        Void,  ///< no value
        Bool,  ///< one bit in a register, one byte in memory
        I16,   ///< 16-bit integer
        I32,   ///< 32-bit integer
        I64,   ///< 64-bit integer
        F16,   ///< IEEE half precision
        F32,   ///< IEEE single precision
        F64,   ///< IEEE double precision
        Ptr    ///< an address: a variable slot, a string, or the first element of an array
    };

    /**
     * @brief Tells whether a type is a floating-point type.
     */
    bool isFloat(Type type);

    /**
     * @brief Tells whether a type is an integer type (bool is not).
     */
    bool isInteger(Type type);

    /**
     * @brief Gives the size in memory of a value of a type, in bytes.
     */
    std::size_t sizeOf(Type type);

    /**
     * @brief Gives the name of a type as it is written in a dump, such as "i32".
     */
    const char *typeName(Type type);

    /**
     * @brief The static shape of an array: a vector or a matrix of one element type.
     *
     * Elements are stored row by row. A vector has no rows and @c cols elements.
     */
    struct Shape {
        Type elem = Type::Void;  ///< the element type, Void when the value is not an array
        long rows = 0;           ///< the rows of a matrix
        long cols = 0;           ///< the length of a vector, the columns of a matrix
        bool matrix = false;     ///< whether this is a matrix

        /// Tells whether this describes an array.
        bool isArray() const {
            return elem != Type::Void;
        }

        /// Gives the number of elements.
        long count() const {
            return matrix ? rows * cols : cols;
        }

        /// Gives the size of the array in bytes.
        std::size_t bytes() const {
            return static_cast<std::size_t>(count()) * sizeOf(elem);
        }

        bool operator==(const Shape &other) const {
            return elem == other.elem && rows == other.rows && cols == other.cols &&
                   matrix == other.matrix;
        }
    };

    /// The number of a value, within one function. -1 is no value.
    using ValueId = int;

    /// The number of a basic block, within one function. -1 is no block.
    using BlockId = int;

    inline constexpr int kNone = -1;  ///< no value and no block

    /**
     * @brief What is known about a value.
     */
    struct ValueInfo {
        Type type = Type::Void;  ///< the type of the value
        Shape shape;             ///< for an address of an array, the shape of that array
    };

    /**
     * @brief The operations of the IR.
     */
    enum class Opcode {
        ConstInt,     ///< an integer constant: type, integer
        ConstFloat,   ///< a floating constant: type, real
        ConstString,  ///< the address of a string literal: integer is its index in the module
        Binary,       ///< bin on two operands of the same type
        Neg,          ///< the negation of a number
        Not,          ///< the negation of a bool
        Compare,      ///< cmp on two operands of type @c type, giving a bool
        Convert,      ///< a scalar of type @c type converted to type @c to
        Alloca,       ///< the address of a slot that holds one value of type @c type
        Load,         ///< the value of type @c type at an address
        Store,    ///< stores a value of type @c type at an address: args are the address and the
                  ///< value
        Buffer,   ///< the address of new storage for an array of shape @c shape
        Alias,    ///< a name for the array that another value addresses
        Element,  ///< the address of element args[1] of the array at args[0]
        Row,      ///< the address of row args[1] of the matrix at args[0], of shape @c shape
        Copy,     ///< copies the array args[1] over the array args[0], both of shape @c shape
        Zero,     ///< sets every element of the array args[0], of shape @c shape, to zero
        ConvertArray,  ///< converts the array args[1] of shape @c source into args[0] of shape @c
                       ///< shape
        Elementwise,   ///< args[0] = args[1] bin args[2], element by element
        Scale,         ///< args[0] = args[1] bin the scalar args[2], element by element
        ArrayNeg,      ///< args[0] = the negation of args[1], element by element
        Fused,         ///< args[0] = a formula of element-wise operations, see FusedStep
        Transpose,     ///< args[0] = the transpose of the matrix args[1], of shape @c source
        MatMul,        ///< args[0] = args[1] times args[2], see MatMulInfo
        Call,          ///< a call of the function @c text with the arguments args
        Br,            ///< jumps to targets[0]
        CondBr,        ///< jumps to targets[0] when args[0] is true, to targets[1] otherwise
        Ret            ///< returns args[0], or nothing
    };

    /// The binary operators on numbers.
    enum class BinOp { Add, Sub, Mul, Div, Rem };

    /// The comparison operators.
    enum class CmpOp { Eq, Ne, Lt, Le, Gt, Ge };

    /// The ways a matrix product can be computed.
    enum class Kernel {
        Inline,   ///< loops written in the function
        Blocked,  ///< a call to a blocked, threaded kernel of the runtime
        Blas,     ///< a call to a BLAS routine, on the CPU
        Cuda      ///< cuBLAS, on the GPU
    };

    /**
     * @brief What a matrix product needs to know besides its operands.
     *
     * The product multiplies an m by k matrix with a k by n matrix. A product of a matrix with a
     * vector has n equal to 1.
     */
    struct MatMulInfo {
        long m = 0;                      ///< rows of the left operand and of the result
        long k = 0;                      ///< columns of the left operand, rows of the right one
        long n = 0;                      ///< columns of the right operand and of the result
        bool leftGrouped = false;        ///< the left operand was written in parentheses
        bool rightGrouped = false;       ///< the right operand was written in parentheses
        Kernel kernel = Kernel::Inline;  ///< how the product is computed
    };

    /**
     * @brief One step of the formula of a fused operation.
     *
     * The formula is written in postfix order and works on a stack of numbers. It is computed
     * for each element of the result, so the arrays it reads are read once, and the arrays between
     * its operations do not exist.
     */
    struct FusedStep {
        /// What the step does.
        enum class Do {
            Input,   ///< pushes the element of the array args[1 + input], or the scalar args[1 +
                     ///< input]
            Binary,  ///< pops two numbers of type @c type and pushes the result of @c bin
            Negate,  ///< pops a number of type @c type and pushes its negation
            Convert  ///< pops a number of type @c type and pushes it converted to type @c to
        };

        Do what = Do::Input;     ///< the operation
        int input = 0;           ///< the operand, for Input
        BinOp bin = BinOp::Add;  ///< the operator, for Binary
        Type type = Type::Void;  ///< the type of the numbers
        Type to = Type::Void;    ///< the type a Convert gives
    };

    /**
     * @brief One operation.
     *
     * Which fields mean something depends on the opcode, see Opcode.
     */
    struct Instruction {
        Opcode op = Opcode::Br;     ///< what the operation does
        ValueId result = kNone;     ///< the value it defines, if any
        std::vector<ValueId> args;  ///< its operands
        Type type = Type::Void;     ///< the type it works on
        Type to = Type::Void;       ///< the type a Convert gives
        BinOp bin = BinOp::Add;     ///< the operator of Binary, Elementwise, Scale
        CmpOp cmp = CmpOp::Eq;      ///< the operator of Compare
        long long integer = 0;      ///< the value of ConstInt, the index of ConstString
        double real = 0.0;          ///< the value of ConstFloat
        std::string text;           ///< the callee of Call
        Shape shape;                ///< the shape an array operation produces
        Shape source;               ///< the shape of the operand of ConvertArray, Transpose
        std::array<BlockId, 2> targets{kNone, kNone};  ///< the blocks Br and CondBr jump to
        MatMulInfo matmul;                             ///< the details of a MatMul
        std::vector<FusedStep> steps;                  ///< the formula of a Fused
    };

    /**
     * @brief A basic block: instructions that run in order and end in a jump or a return.
     */
    struct Block {
        std::string label;              ///< a name for dumps
        std::vector<Instruction> code;  ///< the instructions, the last one a Br, CondBr or Ret
        bool terminated = false;        ///< whether the last instruction ends the block
    };

    /**
     * @brief A parameter of a function.
     */
    struct Param {
        std::string name;          ///< the identifier
        Type type = Type::Void;    ///< the type of the value, Ptr for an array
        Shape shape;               ///< the shape, for an array
        ValueId incoming = kNone;  ///< the value the caller passes
        ValueId storage = kNone;   ///< the slot or array the body reads and writes
        bool written = false;      ///< whether the body writes to the parameter
    };

    /**
     * @brief A function.
     *
     * An array result is not returned: the caller passes the address of the array that receives
     * it as the first argument, @c resultArg.
     */
    struct Function {
        std::string name;                ///< the identifier in the program
        Type ret = Type::Void;           ///< the type of the result, Void for none or for an array
        Shape retShape;                  ///< the shape of an array result
        ValueId resultArg = kNone;       ///< the hidden first argument of an array result
        std::vector<Param> params;       ///< the parameters, in order
        std::vector<ValueInfo> values;   ///< every value of the function, by number
        std::vector<Instruction> frame;  ///< slots and arrays, created at the entry of the function
        std::vector<Instruction> setup;  ///< what runs at the entry, before the first block
        std::vector<Block> blocks;       ///< the blocks, the first one runs first
    };

    /**
     * @brief A whole program.
     */
    struct Module {
        std::vector<Function> functions;   ///< the functions, in the order they are defined
        std::vector<std::string> strings;  ///< the string literals
        bool usesBlas = false;             ///< whether a matrix product calls the BLAS
        bool usesCuda = false;             ///< whether a matrix product runs on the GPU
        bool usesBlocked = false;          ///< whether a matrix product calls the blocked kernels
    };

}  // namespace octac::ir
