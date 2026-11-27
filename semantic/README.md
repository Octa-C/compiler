# OctaC Semantic Analysis

The semantic checks of the OctaC language. They run inside the [parser](../parser/README.md),
in the same pass: the parser calls one function of `Actions` at each action symbol of the
translation scheme, and `Sema` implements those functions.

## Usage

The checks are part of the compiler driver, which the Makefile in the repository root builds
as `build/octacc`. Without a dump flag the compiler lexes, parses and checks the file:

```sh
build/octacc <file.oc>       # print every error and warning, nothing for a valid program
build/octacc -v <file.oc>    # the same, then a line that counts errors and warnings
```

A diagnostic is printed as soon as it is found, so the diagnostics come in the order of the
source. The exit code is `1` when there was an error and `0` otherwise, because a program
with only warnings still compiles. A lexical error stops the compiler before parsing.

## How it works

1. **Action symbols.** `Actions` is the interface the parser calls. Each function is one
   action symbol, such as `initialize`, `arithmetic`, `call` or `condition`. An expression is
   described by its `Type`, which also holds the constant value when it is known at compile
   time. `NoActions` checks nothing, and the parser uses it for `-fdump-parse-tree`.
2. **Scopes and functions.** `Sema` keeps a `SymbolTable` for the variables and parameters in
   scope, a table of the functions defined so far, and the context of the statement being
   read: the current function, how many loops and caseofs enclose it, and the labels of the
   open caseofs. A function is defined before its body is read, so it can call itself.
3. **Errors do not cascade.** An expression that already has an error gets the error type,
   and nothing more is reported about it. A name is declared even when its initial value has
   an error. After a syntax error, `Sema` does not report an undeclared variable in the rest
   of that function, and does not report an undeclared function once a function header was
   skipped, because the declaration may have been in the code the parser skipped.
4. **Constants are judged by value.** `i16 s = 7;` has no warning because 7 fits in `i16`,
   while `i16 s = 40000;` warns. `fold.cpp` computes an operator on two scalar constants in
   128 bits, so an overflow is reported with its exact value.
5. **Sizes are known at compile time.** A vector or matrix variable has its sizes written, or
   takes them from its initial value, as in `vector<i32> v = [1, 2, 3];`. A parameter or a
   return type must have its sizes written, so `function f(vector<i32> v)` is an error.
6. **Reachability.** The parser passes `Outcomes` up through the statements: a set of
   `Next`, `Returns`, `Breaks` and `Continues`. The set decides the warnings for unreachable
   code and for a function that can end without returning a value.

## Layout

```
semantic
├── include
│   ├── actions.hpp         # Actions and NoActions
│   ├── fold.hpp            # Operator, exact folding of constants
│   ├── outcomes.hpp        # Outcomes and the functions that combine them
│   ├── sema.hpp            # Sema
│   ├── symbol_table.hpp    # Symbol and Function records, SymbolTable
│   └── type.hpp            # Type, conversions and constant helpers
└── src
    ├── fold.cpp            # constant folding in 128 bits
    ├── sema.cpp            # one function per action symbol
    ├── symbol_table.cpp    # the stack of scopes
    └── type.cpp            # type names, widening, narrowing, constant fits
```

## Testing

The tests live in `tests/semantic` and run with `make test` from the repository root. Each
`tests/semantic/cases/<name>.oc` is run through `octacc`, which checks the diagnostics on
stderr against `tests/semantic/expected/<name>.stderr` (none expected when that file does not
exist) and the exit code.
