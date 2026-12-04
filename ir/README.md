# OctaC IR

The intermediate representation of the compiler. The parser and `Sema` build it while they read
the program, so there is no tree between the source and the IR.

```
tokens -> Parser -> Sema -> ir::Builder -> ir::Module
```

## Usage

`-fdump-ir` prints the IR of a program that has no errors, one instruction per line, and
stops:

```sh
build/octacc -fdump-ir prog.oc
build/octacc -fdump-ir prog.oc -o prog.ir    # write it to a file
```

For `function main() -> i32 { return 6 * 7; }` it prints:

```
function main() -> i32
  frame %0 = slot i32
 b0 (body0):
    %1 = const i32 42
    store %0, %1
    br b1
 b1 (exit1):
    %2 = load i32 %0
    ret %2
```

The `frame` lines are the slots and arrays that the function makes when it starts. Each block
is written with its number and a label that says what it is for, and each value is `%` and a
number. The constant `6 * 7` was folded by `Sema`, so the IR holds 42.

## The IR

A `Module` holds the functions and the string literals. A `Function` has a list of values, a
`frame` of slots and arrays that are made when the function starts, `setup` code that copies
the parameters, and basic blocks. A block ends in `Br`, `CondBr` or `Ret`. The IR is not in SSA
form across blocks: a variable is a slot that is loaded and stored.

Values have a `Type`: `Bool`, `I16`, `I32`, `I64`, `F16`, `F32`, `F64` or `Ptr`. A `Ptr` is the
address of a slot, of a string, or of an array.

### Arrays

A vector or a matrix is an address with a static `Shape`: the element type and the sizes, which
are always known. The elements are stored row by row. Arrays have value semantics:

- an assignment, an initialization and a `return` copy the elements;
- a row of a matrix, `m[i]`, is a view of the storage of the matrix, so that `m[i] = v` and
  `m[i][j] = x` write into `m`;
- an array expression writes its result into a temporary, made once per expression at the entry
  of the function, so a loop does not allocate.

A function receives the address of each array argument. A parameter that the body never writes
is the array of the caller, which is not copied. A parameter that the body writes is copied at
the entry of the function, so the caller never sees the change. A function that returns an array
receives the address of the array that holds the result as a hidden first argument.

### Operations on arrays

`Elementwise`, `Scale`, `ArrayNeg`, `Transpose`, `Copy`, `ConvertArray` and `Zero` become loops
or a `memmove`. `MatMul` is the product of an m by k matrix with a k by n matrix. A product of
a matrix and a vector is a `MatMul` with n equal to 1. The operands of a product have the type
of its result, which is the common type of the operands, so `i16` matrices are converted to
`i32` first.

## Meaning of the constructs

These are the rules the generated code follows.

- An integer operation wraps around on overflow. Integer division truncates toward zero and a
  remainder takes the sign of the dividend. Dividing by zero is not defined, and neither is dividing
  the smallest integer by -1. Operands are evaluated from left to right.
- A conversion to a narrower integer keeps the low bits. A conversion from a float to an integer
  truncates toward zero, and is not defined when the value does not fit.
- `until (c) { ... }` repeats the body while `c` is false, and tests before the first run.
  `do { ... } until (c);` runs the body, then repeats it while `c` is false.
- `for (T i = a ... b)` runs for each value from `a` to `b`, both included, and not at all
  when `a` is larger than `b`. The bounds are evaluated once. The variable `i` gets the value
  of a hidden counter at the start of each iteration, so changing `i` in the body does not
  change the iterations, and a bound at the top of the type does not make the loop run forever.
- `for (T x in c)` runs for each element of a vector or each row of a matrix, in order.
- `caseof` compares the value with each label in order and runs the statements of the first
  that matches, then leaves the `caseof`. There is no fall through. A `break` in an arm leaves the
  `caseof`, and `continue` goes to the next iteration of the loop around it.
- `and` and `or` evaluate the right operand only when the left one does not decide the result.
- A function that reaches its end returns the zero value of its type: 0, 0.0, `false`, the empty
  string, or an array of zeros. `main` returns 0.
- A string is the address of a text that ends in a zero byte. A string literal is a constant.
  `+` makes a new string that is never freed. Strings are compared by their characters.
- An array of `f16` is multiplied with the sums added in `f32` and rounded once at the end.

## Layout

```
ir
├── include
│   ├── builder.hpp   # Builder, the interface Sema writes the IR with
│   ├── dump.hpp      # dump, the text of -fdump-ir
│   └── ir.hpp        # Module, Function, Block, Instruction, Type, Shape
├── src
│   ├── builder.cpp
│   ├── dump.cpp
│   └── ir.cpp
└── README.md
```
