#pragma once

#include <string>
#include <vector>

#include "ir.hpp"

namespace octac::ir {

    /**
     * @brief Builds the IR of a Module, one instruction at a time.
     *
     * The builder has a current function and a current block. Every function that makes a value
     * or an operation adds an instruction at the end of the current block. When the current block
     * already ends in a jump, the instruction goes into a new block that nothing jumps to, so the
     * code after a `return` or a `break` is kept without disturbing the block structure.
     */
    class Builder {
    public:
        /**
         * @param target The module that receives the functions.
         */
        explicit Builder(Module &target);

        /**
         * @brief Starts a function. Its parameters are added next, then startBody() is called.
         *
         * @param name The identifier of the function.
         * @param ret The type of the result: Void, a scalar type, or Ptr for a string.
         * @param retShape The shape of the result when it is an array, which is then passed by the
         *        caller and not returned.
         */
        void beginFunction(const std::string &name, Type ret, const Shape &retShape);

        /**
         * @brief Adds a parameter to the function that is being started.
         *
         * @param name The identifier of the parameter.
         * @param type The type of the parameter, Ptr for a string or an array.
         * @param shape The shape of the parameter when it is an array.
         * @return The slot that holds a scalar parameter, or the array that holds an array
         *         parameter. The body reads and writes this value.
         */
        ValueId addParam(const std::string &name, Type type, const Shape &shape);

        /**
         * @brief Ends the parameters and opens the first block of the body.
         */
        void startBody();

        /**
         * @brief Ends the function: gives it its exit block and its entry code.
         *
         * Control must already have been sent to exitBlock() on every path.
         */
        void endFunction();

        /**
         * @brief Tells whether a function is being built.
         */
        bool active() const;

        /**
         * @brief Gives the function that is being built.
         */
        Function &function();

        /**
         * @brief Gives the slot of the result of the function, for a scalar result.
         */
        ValueId resultSlot() const;

        /**
         * @brief Gives the hidden argument that receives an array result.
         */
        ValueId resultArray() const;

        /**
         * @brief Gives the block every return jumps to.
         */
        BlockId exitBlock() const;

        /**
         * @brief Records that the body writes to a slot or an array.
         *
         * A parameter that is never written is not copied at the entry of the function.
         *
         * @param storage The slot or array that is written.
         */
        void markWritten(ValueId storage);

        // blocks

        /**
         * @brief Makes a block, without placing it.
         *
         * @param hint A word for the label in dumps.
         * @return The block.
         */
        BlockId newBlock(const std::string &hint);

        /**
         * @brief Makes a block the place where the next instruction goes.
         */
        void place(BlockId block);

        /**
         * @brief Gives the block the next instruction goes into.
         */
        BlockId current() const;

        /**
         * @brief Tells whether the current block can still take instructions.
         */
        bool open() const;

        /**
         * @brief Jumps to a block, unless the current block already ends.
         */
        void br(BlockId target);

        /**
         * @brief Jumps to one of two blocks by a bool.
         */
        void condBr(ValueId condition, BlockId whenTrue, BlockId whenFalse);

        /**
         * @brief Returns from the function, with a value or without.
         */
        void ret(ValueId value = kNone);

        // scalars

        ValueId constInt(Type type, long long value);
        ValueId constFloat(Type type, double value);
        ValueId constBool(bool value);
        ValueId constString(const std::string &text);
        ValueId binary(BinOp op, ValueId left, ValueId right);
        ValueId negate(ValueId value);
        ValueId logicalNot(ValueId value);
        ValueId compare(CmpOp op, ValueId left, ValueId right);

        /**
         * @brief Converts a scalar to another type.
         *
         * @return The converted value, which is the same value when the types are the same.
         */
        ValueId convert(ValueId value, Type to);

        /**
         * @brief Makes a slot for one value of a type, at the entry of the function.
         */
        ValueId slot(Type type);
        ValueId load(ValueId address, Type type);
        void store(ValueId address, ValueId value);

        // arrays

        /**
         * @brief Makes storage for an array, at the entry of the function.
         *
         * @param shape The shape of the array.
         * @param temporary Whether the array holds the result of an expression, as opposed to a
         *        variable. The passes may merge or redirect the operations that fill a
         *        temporary, but not those that fill a variable.
         */
        ValueId buffer(const Shape &shape, bool temporary = false);

        /**
         * @brief Gives the address of an element of an array.
         *
         * @param array The array.
         * @param index An i64 index.
         */
        ValueId element(ValueId array, ValueId index);

        /**
         * @brief Gives the row of a matrix as a vector that shares the matrix's storage.
         */
        ValueId row(ValueId matrix, ValueId index);

        void copy(ValueId destination, ValueId source);
        void zero(ValueId destination);
        void convertArray(ValueId destination, ValueId source);
        void elementwise(BinOp op, ValueId destination, ValueId left, ValueId right);
        void scale(BinOp op, ValueId destination, ValueId array, ValueId scalar);
        void arrayNegate(ValueId destination, ValueId array);
        void transpose(ValueId destination, ValueId source);

        /**
         * @brief Multiplies a matrix with a matrix or a vector.
         *
         * @param destination The result.
         * @param left An m by k matrix.
         * @param right A k by n matrix, or a vector of k elements.
         * @param leftGrouped Whether the left operand was written in parentheses.
         * @param rightGrouped Whether the right operand was written in parentheses.
         */
        void matmul(ValueId destination, ValueId left, ValueId right, bool leftGrouped,
                    bool rightGrouped);

        /**
         * @brief Calls a function by name.
         *
         * @param callee The name of the function.
         * @param ret The type of the result, Void for none.
         * @param args The arguments.
         * @return The result, or kNone.
         */
        ValueId call(const std::string &callee, Type ret, const std::vector<ValueId> &args);

        // information

        const ValueInfo &info(ValueId value) const;
        Type typeOf(ValueId value) const;
        const Shape &shapeOf(ValueId value) const;

    private:
        Module &module;                ///< where the functions go
        Function *fn = nullptr;        ///< the function being built
        BlockId cur = kNone;           ///< the current block
        ValueId slotOfResult = kNone;  ///< the slot of a scalar result
        BlockId exit = kNone;          ///< the block every return jumps to

        /// Makes a value.
        ValueId newValue(Type type, const Shape &shape = Shape{});

        /// Adds an instruction to the current block, opening a new one when it has ended.
        Instruction &emit(Opcode op, Type type);

        /// Adds an instruction to the frame of the function.
        Instruction &frame(Opcode op, Type type);
    };

}  // namespace octac::ir
