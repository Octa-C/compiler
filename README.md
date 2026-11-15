<div align="center">
  <img alt="The OctaC logo" src="assets/logo.svg" width="25%">

A statically typed, C-structured language for numerical and matrix computation.

[Documentation] | [Lexer] | [Parser] | [Contributing]
</div>

This is the main source code repository for OctaC. It contains the compiler and
its test suite.

[Documentation]: https://github.com/Octa-C/octac-docs
[Lexer]: lexer/README.md
[Parser]: parser/README.md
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
| Parsing | Done ([parser/](parser/README.md)) |
| Semantic analysis | Done, in one pass with the parser ([combined/](combined/)) |
| Code generation | Not started |

## Quick Start

Requires `g++`, `make` and Python 3.

```sh
make
build/octacc tests/semantic/cases/trace_example.oc            # lex, parse and check
build/octacc --report tests/semantic/cases/trace_example.oc   # the same, then a summary line
build/octacc --emit-tokens tests/lexer/cases/sample.oc
```

Without an option the compiler lexes, parses and checks the program. It prints
nothing for a valid program and exits with 0; otherwise it prints each error and
warning with its line and column, and exits with 1 if there was an error.
`--report` adds a last line that names the kind of errors found (lexical, syntax
or semantic), or says `octacc: semantic analysis succeeded`. A lexical error
stops before parsing. Parsing and checking are one pass: `combined::Analyzer`
is the parser with the semantic actions inside each nonterminal function. Its
semantic messages are held until the end and dropped if there was a syntax
error, so a program with a syntax error is never half checked.

`--emit-tokens` stops after lexical analysis and prints each token as
`<TYPE, value>`, one per line, ending with `<COMPILER_EOF,>`. See the
[lexer README](lexer/README.md) for the output format, error reporting and how
the DFA works. `--emit-parse-tree` stops after parsing and prints the parse tree,
described in the [parser README](parser/README.md). Run `build/octacc --help` for
every option.

## Building and Testing

```sh
make            # builds build/octacc
make test       # builds, then runs the pytest suite
make format     # formats the sources with clang-format
make clean      # removes build/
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
│   │   ├── parse_tree.hpp            # NonTerminal enum, ParseNode struct, tree printer
│   │   └── parser.hpp                # Parser class
│   ├── src
│   │   ├── parse_tree.cpp            # nonterminal names and the tree printer
│   │   └── parser.cpp                # one function per nonterminal, error recovery
│   ├── tools
│   │   ├── js
│   │   │   ├── parse_tree_layout.js  # tree layout used by the HTML page
│   │   │   └── parse_tree_view.js    # expand, collapse, pan and zoom in the HTML page
│   │   └── visualize_parse_tree.py   # draws a parse tree as SVG or HTML
│   └── README.md                     # parse tree format, error recovery and design
├── combined
│   ├── include
│   │   └── analyzer.hpp              # Analyzer: parser + semantic actions, one pass
│   └── src
│       └── analyzer.cpp              # one function per nonterminal: parse it, run its actions
├── semantic
│   ├── include
│   │   ├── checker.hpp               # Checker, the earlier second pass over the parse tree
│   │   ├── symbol_table.hpp          # Symbol and Function records, SymbolTable
│   │   └── type.hpp                  # Type struct, conversion and constant helpers
│   └── src
│       ├── checker.cpp               # one function per nonterminal, every semantic check
│       ├── symbol_table.cpp          # the stack of scopes
│       └── type.cpp                  # type names, widening, narrowing, constant fits
├── specs
│   └── tokens.txt                    # the token set, source of truth for the lexer
├── tests
│   ├── driver/                       # command line tests
│   ├── lexer/                        # token stream and diagnostics tests
│   ├── parser/                       # parse tree, diagnostics and tools tests
│   └── semantic/                     # programs and their expected semantic diagnostics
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
