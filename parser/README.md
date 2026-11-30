# OctaC Parser

The syntax analyser for the OctaC language. It reads the token stream produced by
the [lexer](../lexer/README.md) and checks it against the LL(1) grammar of the
language. It calls the semantic actions as it reads each production.

## Usage

The parser is built into the compiler driver, which the Makefile in the repository
root builds as `build/octacc`. The `-fsyntax-only` flag checks only the syntax and stops.

```sh
build/octacc <file.oc>                   # parse and check the file, report errors only
build/octacc -fsyntax-only <file.oc>      # check only the syntax
```

`-fsyntax-only` cannot be combined with `-fdump-tokens`. Parsing starts only when the lexer
found no errors.

### Errors

A syntax error is written to stderr in the same form as a lexical error, naming the
token the grammar allows and the token found:

```
main.oc:2:13: error: expected an expression but found ';'
 2 |     i32 x = ;
   |             ^
```

After an error the parser skips to a point where parsing can continue, so one run
reports many errors. Inside a block it skips to the end of the statement. Elsewhere
it skips to the next `function`.

Exit codes are the ones of the compiler driver: `0` for no errors, `1` when the file
had lexical, syntax or semantic errors, `2` for a usage error or an unreadable file.

## Testing

The parser tests live in `tests/parser` and run with `make test` from the repository
root. Each `tests/parser/cases/<name>.oc` is run through `octacc -fsyntax-only` as one test,
which checks:

- the diagnostics printed to stderr against
  `tests/parser/expected/diagnostics/<name>.stderr`. When that file does not exist,
  no diagnostics are expected.
- the exit code, which should be `1` when diagnostics are expected and `0` otherwise.

## How it works

The parser is a recursive descent parser. The grammar is LL(1), so one token of
lookahead picks every production.

1. **One function per nonterminal.** `Parser` has a private function for each
   nonterminal in the grammar, named after it (`stmts`, `exprP`, `stmtP3`, ...). A
   nonterminal with primes in the grammar is named with `P` instead, followed by the
   number of primes from two upwards: `Stmt'` is `stmtP`, `Stmt''` is `stmtP2`. Two helpers add symbols that several productions share:
   `function` for `FUNCTION ID ( Params ) -> Type { Stmts }` and `bracedStmts` for
   `{ Stmts }`.
2. **Action symbols.** Where a production has an action symbol, the function calls the
   matching function of `semantic::Actions`. An inherited attribute is a parameter of the
   nonterminal's function and a synthesized attribute is an output parameter. With the
   `-fsyntax-only` flag the parser is given `NoActions`, so the syntax is checked without any
   semantic check.
3. **Lookahead.** A function looks at the next token with `peek` and `check`, and
   chooses the production from it. An empty production is taken when the next token
   is not the start of the non-empty one.
4. **Matching terminals.** `match` consumes a token of the required type and returns it.
   `consume` does the same for the token already known to be there.
5. **Errors and recovery.** `match` and the failing branches of a function throw
   `SyntaxError` after reporting. `stmtsP` catches it and skips the rest of the
   statement, and `program` and `programP` catch it and skip to the next function.
   Brace depth is tracked, so skipping a broken statement leaves the enclosing
   block intact. Two errors at the same token are reported once.

## Layout

```
parser
├── include
│   └── parser.hpp   # Parser class
├── src
│   └── parser.cpp   # one function per nonterminal, error recovery
└── README.md
```
