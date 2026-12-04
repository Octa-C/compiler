# OctaC Parser

The syntax and semantic analysis of the OctaC language, and the building of its IR, in one pass.
The parser reads the token stream produced by the [lexer](../lexer/README.md) and checks it
against the LL(1) grammar of the language. At each action symbol of the translation scheme it
calls one function of `Actions`, and `Sema` implements those functions, so the meaning of the
program is checked while it is read. `Sema` also writes the [IR](../ir/README.md) of every
construct it accepts.

## Usage

The parser is built into the compiler driver, which the Makefile in the repository root builds
as `build/octacc`. Without a dump flag the compiler lexes, parses and checks the file, and builds
its IR:

```sh
build/octacc <file.oc>                   # print every error and warning, nothing for a valid program
build/octacc -v <file.oc>                # the same, then a line that counts errors and warnings
build/octacc -fdump-ir <file.oc>         # print the IR of a program that has no errors
```

Parsing starts only when the lexer found no errors.

A diagnostic is printed as soon as it is found, so the diagnostics come in the order of the
source. The exit code is `1` when there was an error and `0` otherwise, because a program with
only warnings still compiles. It is `2` for a usage error or an unreadable file.

### Errors

A syntax error is written to stderr in the same form as a lexical error, naming the token the
grammar allows and the token found:

```
main.oc:2:13: error: expected an expression but found ';'
 2 |     i32 x = ;
   |             ^
```

After an error the parser skips to a point where parsing can continue, so one run reports many
errors. Inside a block it skips to the end of the statement. Elsewhere it skips to the next
`function`.

## How the parser works

The parser is a recursive descent parser. The grammar is LL(1), so one token of lookahead picks
every production.

1. **One function per nonterminal.** `Parser` has a private function for each nonterminal in the
   grammar, named after it (`stmts`, `exprP`, `stmtP3`, ...). A nonterminal with primes in the
   grammar is named with `P` instead, followed by the number of primes from two upwards: `Stmt'`
   is `stmtP`, `Stmt''` is `stmtP2`. Two helpers add symbols that several productions share:
   `function` for `FUNCTION ID ( Params ) -> Type { Stmts }` and `bracedStmts` for `{ Stmts }`.
2. **Action symbols.** Where a production has an action symbol, the function calls the matching
   function of `semantic::Actions`. An inherited attribute is a parameter of the nonterminal's
   function and a synthesized attribute is an output parameter. An expression carries a
   `semantic::Value`, which holds its type and where it is in the IR.
3. **Lookahead.** A function looks at the next token with `peek` and `check`, and chooses the
   production from it. An empty production is taken when the next token is not the start of the
   non-empty one.
4. **Matching terminals.** `match` consumes a token of the required type and returns it.
   `consume` does the same for the token already known to be there.
5. **Errors and recovery.** `match` and the failing branches of a function throw `SyntaxError`
   after reporting. `stmtsP` catches it and skips the rest of the statement, and `program` and
   `programP` catch it and skip to the next function. Brace depth is tracked, so skipping a
   broken statement leaves the enclosing block intact. Two errors at the same token are reported
   once.

## How the semantic checks work

1. **Action symbols.** `Actions` is the interface the parser calls. Each function is one action
   symbol, such as `initialize`, `arithmetic`, `call` or `ifCondition`. An expression is described
   by its `Value`: the `Type`, which also holds the constant value when it is known at compile
   time, and where the value is in the IR.
2. **Scopes and functions.** `Sema` keeps a `SymbolTable` for the variables and parameters in
   scope, a table of the functions defined so far, and the context of the statement being read:
   the current function, how many loops and caseofs enclose it, and the labels of the open
   caseofs. A function is defined before its body is read, so it can call itself.
3. **Errors do not cascade.** An expression that already has an error gets the error type, and
   nothing more is reported about it. A name is declared even when its initial value has an
   error. After a syntax error, `Sema` does not report an undeclared variable in the rest of that
   function, and does not report an undeclared function once a function header was skipped,
   because the declaration may have been in the code the parser skipped.
4. **Constants are judged by value.** `i16 s = 7;` has no warning because 7 fits in `i16`, while
   `i16 s = 40000;` warns. `fold.cpp` computes an operator on two scalar constants in 128 bits,
   so an overflow is reported with its exact value.
5. **Sizes are known at compile time.** A vector or matrix variable has its sizes written, or
   takes them from its initial value, as in `vector<i32> v = [1, 2, 3];`. A parameter or a return
   type must have its sizes written, so `function f(vector<i32> v)` is an error.
6. **The IR.** `Sema` writes the IR through an `ir::Builder` as it checks, and stops writing at
   the first error, because the program is not going to be compiled. A constant has no IR until
   something uses it: a literal and the operations on literals are folded, and the code that makes
   the constant is written where it is used. A variable or an element has the address of its
   storage, and is loaded when its value is needed. The statements of control flow, such as `if`,
   the loops and `caseof`, have actions at their start, between their parts and at their end,
   which make the blocks and the jumps. An `and` or an `or` has an action before its right
   operand, because that operand runs only when the left one does not decide the result. A `Sema`
   made without a builder only checks, which is how the unit tests use it.
7. **Reachability.** The parser passes `Outcomes` up through the statements: a set of `Next`,
   `Returns`, `Breaks` and `Continues`. The set decides the warnings for unreachable code and for
   a function that can end without returning a value.

The actions of `Sema` are in two sets of files. The `sema_*.cpp` files check, and call a function of
an `emit_*.cpp` file when IR should be written. Only the `emit` files should use the `ir::Builder`.

## Testing

The tests run with `make test` from the repository root.

- **Programs.** Each `tests/parser/cases/<category>/<area>/<name>.oc` is run through `octacc` as
  one test. The category says which diagnostics the program has: `none`, `syntax` (syntax errors
  only), `semantic` (semantic errors and warnings only) or `both`. The area groups the cases by
  what they test, such as `arrays`, `functions`, `control`, `scopes` or `grammar`. Each file
  tests one behaviour, and it starts with a comment that says which.

  The expected diagnostics are comments on the line where each one is reported:

  ```
  i32 a = 2;    // expect-error@9: redeclaration of 'a'
  ```

  The kind is `error`, `warning` or `note`, the number after `@` is the column, and the text is
  the whole message. A diagnostic reported on another line gives the offset to it before the
  column, as in `expect-error@+1:1`, which is how one at the end of the input is written. The test
  checks that the printed diagnostics are exactly the expected ones, that nothing else is
  printed, the exit code, which should be `1` when an error is expected and `0` otherwise, and
  that the program is in the folder of its category.
- **IR.** Each `tests/ir/cases/<area>/<name>.oc` is a valid program, run with `-fdump-ir`. The test
  checks the IR it prints against `tests/ir/expected/<area>/<name>.ir`, and that there are no
  diagnostics.
- **Units.** `tests/unit` holds C++ tests that call the code directly, without the driver:
  `Sema` through its actions, the `Parser` with a `Recorder` that writes down the actions it
  receives, and the types, the constant folding, the outcomes and the symbol table. The lexer
  and the utilities have unit tests there too. `unit_tests --list` prints the name of every test,
  and `unit_tests <name>` runs one.
- **Sanitizers.** `make sanitize` builds into `build-asan/` with AddressSanitizer and
  UndefinedBehaviorSanitizer, and runs the same tests.

## Layout

```
parser
├── include
│   ├── actions.hpp         # Actions
│   ├── fold.hpp            # Operator, exact folding of constants
│   ├── outcomes.hpp        # Outcomes and the functions that combine them
│   ├── parser.hpp          # Parser class
│   ├── sema.hpp            # Sema, the semantic checks and the IR they write
│   ├── symbol_table.hpp    # Symbol and Function records, SymbolTable
│   ├── type.hpp            # Type, conversions and constant helpers
│   └── value.hpp           # Value, the attributes of an expression
├── src
│   ├── emit.cpp            # the IR operations the actions share
│   ├── emit_expr.cpp       # the IR of expressions
│   ├── emit_func.cpp       # the IR of functions
│   ├── emit_stmt.cpp       # the IR of statements
│   ├── fold.cpp            # constant folding in 128 bits
│   ├── parser.cpp          # one function per nonterminal, error recovery
│   ├── sema.cpp            # diagnostics, scopes, types and conversions
│   ├── sema_expr.cpp       # the checks of expressions
│   ├── sema_func.cpp       # the checks of functions
│   ├── sema_stmt.cpp       # the checks of statements
│   ├── symbol_table.cpp    # the stack of scopes
│   └── type.cpp            # type names, widening, narrowing, constant fits
└── README.md
```
