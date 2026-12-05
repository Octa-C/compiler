<div align="center">
  <img alt="The OctaC logo" src="assets/logo.svg" width="25%">

A statically typed, C-structured language for numerical and matrix computation.

[Documentation] | [Lexer] | [Parser] | [IR] | [Contributing]
</div>

This is the main source code repository for OctaC. It contains the compiler and
its test suite.

[Documentation]: https://github.com/Octa-C/octac-docs
[Lexer]: lexer/README.md
[Parser]: parser/README.md
[IR]: ir/README.md
[Contributing]: CONTRIBUTING.md

## Features

- **C-like structure:** functions with `-> type` return types, braces and
  semicolons, `//` line comments and compound assignment (`+=`, `-=`, `*=`, `/=`).

- **Sized scalar types:** `i16`, `i32`, `i64`, `f16`, `f32`, `f64` and `bool`,
  plus `string`.

- **Built-in `vector` and `matrix` types** with matrix operators: transpose
  (`'`), element-wise multiply (`.*`) and divide (`./`).

- **Rich control flow:** `if` / `elseif` / `else`, `caseof` / `case` /
  `default`, and three loops: `for`, `do ... until` and `until`, with `break`
  and `continue`.

- **Word-based logic:** `and`, `or`, `not`, `is` and `in` as keywords.

- **Static typing:** types are declared and checked at compile time.

## Status

| Stage | State |
|---|---|
| Lexical analysis | Done ([lexer/](lexer/README.md)) |
| Syntax and semantic analysis | Done, in one pass ([parser/](parser/README.md)) |
| IR generation | Done, in the same pass ([ir/](ir/README.md)) |
| Optimisation and code generation | Not started |

## Quick Start

Requires `g++`, `make` and Python 3.

```sh
make
build/octacc examples/matrix_multiply.oc             # lex, parse and check: silent when the program is valid
build/octacc -v examples/matrix_multiply.oc          # the same, then a summary line
build/octacc examples/shape_mismatch.oc              # prints each error and warning
build/octacc -fdump-ir examples/array_passing.oc     # prints the IR
build/octacc -fdump-tokens examples/matrix_multiply.oc# prints the tokens
```

The programs in [examples/](examples) each show one feature of the language. `matrix_multiply.oc`,
`type_conversion.oc` and `array_passing.oc` are valid, and their annotated IR is in
[examples/ir/](examples/ir). `shape_mismatch.oc` and `wrong_argument.oc` have an error, to show the
diagnostics.

Without an option the compiler lexes, parses and checks the program, and builds its IR. It
prints nothing for a valid program and exits with 0; otherwise it prints each error and
warning with its line and column, and exits with 1 if there was an error.
`-v` adds a last line that counts the errors and warnings. A lexical error
stops before parsing. Parsing, checking and building the IR are one pass: the parser runs the
semantic actions as it reads each production, and each diagnostic is printed as
soon as it is found, in the order of the source. See the
[parser README](parser/README.md).

`-fdump-ir` stops after the program is read and prints the IR as text, one instruction per
line. Nothing is printed when the program has an error. See the [IR README](ir/README.md).

`-fdump-tokens` stops after lexical analysis and prints each token as
`<TYPE, value>`, one per line, ending with `<COMPILER_EOF,>`. See the
[lexer README](lexer/README.md) for the output format, error reporting and how
the DFA works. The parser is described in the [parser README](parser/README.md). Run
`build/octacc --help` for every option.

## Building and Testing

```sh
make            # builds build/octacc
make test       # builds, then runs the pytest suite and the C++ unit tests
make sanitize   # the same tests, built with AddressSanitizer and UndefinedBehaviorSanitizer
make format     # formats the sources with clang-format
make clean      # removes build/ and build-asan/
```

The tests need pytest. Install it into a virtualenv in the repository root,
which `make test` picks up automatically:

```sh
python3 -m venv .venv && .venv/bin/pip install -r requirements.txt
```

## Repository Layout

```
.
├── .github/
├── assets/
├── examples/                         # sample programs
├── ir
│   ├── include
│   │   ├── builder.hpp               # Builder, the interface Sema writes the IR with
│   │   ├── dump.hpp                  # dump, the text of -fdump-ir
│   │   └── ir.hpp                    # Module, Function, Block, Instruction
│   ├── src
│   │   ├── builder.cpp
│   │   ├── dump.cpp
│   │   └── ir.cpp
│   └── README.md                     # the IR and the meaning of the constructs
├── lexer
│   ├── include
│   │   ├── dfa.hpp                   # CharClass, State and Action enums, DFA lookups
│   │   ├── scanner.hpp               # Scanner class
│   │   └── token.hpp                 # TokenType enum, Token struct, lookup declarations
│   ├── src
│   │   ├── dfa.cpp                   # character classes and the transition table
│   │   ├── scanner.cpp               # the scanning loop and line/column tracking
│   │   └── token.cpp                 # token names, keyword and operator lookup tables
│   └── README.md                     # lexer output format and DFA design
├── parser
│   ├── include
│   │   ├── actions.hpp               # Actions, the action symbols the parser calls
│   │   ├── fold.hpp                  # Operator, exact folding of constants
│   │   ├── outcomes.hpp              # Outcomes, how control leaves a statement
│   │   ├── parser.hpp                # Parser class
│   │   ├── sema.hpp                  # Sema, the semantic checks and the IR they write
│   │   ├── symbol_table.hpp          # Symbol and Function records, SymbolTable
│   │   ├── type.hpp                  # Type struct, conversion and constant helpers
│   │   └── value.hpp                 # Value, the attributes of an expression
│   ├── src
│   │   ├── emit.cpp                  # the IR operations the actions share
│   │   ├── emit_expr.cpp             # the IR of expressions
│   │   ├── emit_func.cpp             # the IR of functions
│   │   ├── emit_stmt.cpp             # the IR of statements
│   │   ├── fold.cpp                  # constant folding in 128 bits
│   │   ├── parser.cpp                # one function per nonterminal, error recovery
│   │   ├── sema.cpp                  # diagnostics, scopes, types and conversions
│   │   ├── sema_expr.cpp             # the checks of expressions
│   │   ├── sema_func.cpp             # the checks of functions
│   │   ├── sema_stmt.cpp             # the checks of statements
│   │   ├── symbol_table.cpp          # the stack of scopes
│   │   └── type.cpp                  # type names, widening, narrowing, constant fits
│   └── README.md                     # the grammar, the semantic checks and the tests
├── specs
│   └── tokens.txt                    # the token set, source of truth for the lexer
├── tests
│   ├── driver/                       # command line tests
│   ├── ir/                           # programs and the IR they build
│   ├── lexer/                        # token stream and diagnostics tests
│   ├── parser/                       # programs with the diagnostics they expect
│   └── unit/                         # C++ unit tests of the compiler code
├── utils
│   ├── include
│   │   ├── arg_parser.hpp            # ArgParser, a command line parser
│   │   ├── diagnostics.hpp           # DiagnosticReporter, coloured error output
│   │   ├── file_io.hpp               # readFile
│   │   └── terminal.hpp              # colour detection for standard error
│   └── src/
├── .clang-format                     # formatting rules, applied by make format
├── CONTRIBUTING.md                   # how to contribute
├── Makefile                          # builds build/octacc, runs the tests
├── README.md
├── main.cpp                          # the compiler driver
└── requirements.txt                  # Python packages for the tests
```

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).
