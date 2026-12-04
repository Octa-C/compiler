#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "actions.hpp"
#include "diagnostics.hpp"
#include "outcomes.hpp"
#include "token.hpp"
#include "type.hpp"
#include "value.hpp"

namespace octac::parser {

    /**
     * @brief A recursive descent parser for the LL(1) grammar of OctaC.
     *
     * There is one private function per nonterminal. Each one reads the production it needs by
     * looking at the next token, which is the single token of lookahead the grammar allows.
     *
     * At each point where the production has an action symbol, the parser calls the matching
     * function of the semantic::Actions it was given. An inherited attribute of a nonterminal is
     * a parameter of its function, and a synthesized attribute is an output parameter, so the
     * semantic analysis runs in the same pass as the parsing.
     *
     * A syntax error is reported to the DiagnosticReporter. Parsing then recovers by skipping to
     * the end of the statement, or to the next function, and carries on, so one run finds many
     * errors.
     */
    class Parser {
    public:
        /**
         * @brief Creates a parser over a token stream.
         *
         * @param tokenStream The tokens to parse, ending with the TokenType::CompilerEof token as
         *        returned by Scanner::tokenize. The caller must keep them alive for the lifetime
         *        of the parser.
         * @param diagnostics Receives one error for every syntax error.
         * @param semanticActions Receives the action symbols. The caller must keep it alive for
         *        the lifetime of the parser.
         */
        Parser(const std::vector<lexer::Token> &tokenStream, utils::DiagnosticReporter &diagnostics,
               semantic::Actions &semanticActions);

        /**
         * @brief Parses the whole token stream as a Program.
         *
         * @return true if no syntax error was reported.
         */
        bool parse();

    private:
        /**
         * @brief Thrown after a syntax error has been reported, to unwind to a recovery point.
         */
        struct SyntaxError {};

        const std::vector<lexer::Token> &tokens;  ///< the tokens being parsed
        utils::DiagnosticReporter &reporter;      ///< receives syntax errors
        semantic::Actions &actions;               ///< receives the action symbols
        std::size_t pos = 0;                      ///< index of the next unread token
        std::size_t errors = 0;                   ///< syntax errors reported so far
        std::size_t braceDepth = 0;               ///< `{` consumed minus `}` consumed
        std::size_t nesting = 0;                  ///< statements and expressions being parsed
        std::optional<std::size_t> lastErrorPos;  ///< token index of the last reported error

        /**
         * @brief Returns the next token without consuming it.
         *
         * @return The next token, or the end of input token once the input is exhausted.
         */
        const lexer::Token &peek() const;

        /**
         * @brief Tells whether the next token has a given type.
         *
         * @param type The type to look for.
         * @return true if the next token has type @p type.
         */
        bool check(lexer::TokenType type) const;

        /**
         * @brief Consumes the next token.
         *
         * @return The token, which stays valid for the lifetime of the parser.
         */
        const lexer::Token &consume();

        /**
         * @brief Consumes a token of a given type, or reports a syntax error.
         *
         * @param type The required type.
         * @return The token, which stays valid for the lifetime of the parser.
         * @throws SyntaxError If the next token has another type.
         */
        const lexer::Token &match(lexer::TokenType type);

        /**
         * @brief Reports that the next token is not what the grammar allows.
         *
         * The message reads "expected <what> but found <token>".
         *
         * @param what A description of what the grammar allows at this point.
         */
        void reportExpected(const std::string &what);

        /**
         * @brief Reports a syntax error and unwinds to the nearest recovery point.
         *
         * @param what A description of what the grammar allows at this point.
         * @throws SyntaxError Always.
         */
        [[noreturn]] void fail(const std::string &what);

        /**
         * @brief Reports that statements or expressions nest too deeply, then unwinds like fail.
         *
         * Deeper nesting would need more stack than the parser can rely on.
         *
         * @throws SyntaxError Always.
         */
        [[noreturn]] void tooDeep();

        /**
         * @brief Consumes the next token keeping braceDepth correct.
         */
        void skip();

        /**
         * @brief Skips the rest of a broken statement.
         *
         * Stops after the next `;` or the `}` that closes a block opened by the statement, or
         * before a `}` that closes the enclosing block, a keyword that starts a statement,
         * `case`, `default` or `function`.
         *
         * @param base The value of braceDepth when the broken statement started.
         */
        void recoverStatement(std::size_t base);

        /**
         * @brief Skips to the next `function` keyword, or to the end of input.
         */
        void recoverFunction();

        /**
         * @brief Parses `FUNCTION ID ( Params ) -> Type { Stmts }`.
         *
         * The parameters share one scope with the body.
         */
        void function();

        /**
         * @brief Parses `{ Stmts }`.
         *
         * @param out The outcomes of the statements.
         * @param scoped Whether the statements have a scope of their own.
         * @return The closing `}`.
         */
        const lexer::Token &bracedStmts(semantic::Outcomes &out, bool scoped);

        /**
         * @brief Parses `Program -> FUNCTION ID ( Params ) -> Type { Stmts } ProgramP`.
         */
        void program();

        /**
         * @brief Parses `ProgramP -> FUNCTION ID ( Params ) -> Type { Stmts } ProgramP | empty`.
         */
        void programP();

        /**
         * @brief Parses `Params -> ParamList | empty`.
         *
         * @param types Receives the type of each parameter, in order.
         */
        void params(std::vector<semantic::Type> &types);

        /**
         * @brief Parses `ParamList -> Type ID ParamListP`.
         *
         * @param types Receives the type of each parameter, in order.
         */
        void paramList(std::vector<semantic::Type> &types);

        /**
         * @brief Parses `ParamListP -> , Type ID ParamListP | empty`.
         *
         * @param types Receives the type of each parameter, in order.
         */
        void paramListP(std::vector<semantic::Type> &types);

        /**
         * @brief Parses `Type -> SCALAR | STRING | VECTOR < SCALAR TypeP | MATRIX < SCALAR TypeP2`.
         *
         * @param value Receives the type that was written.
         */
        void type(semantic::Type &value);

        /**
         * @brief Parses `TypeP -> > | , INT >`.
         *
         * @param scalar The SCALAR token of the element type.
         * @param value Receives the vector type.
         */
        void typeP(const lexer::Token &scalar, semantic::Type &value);

        /**
         * @brief Parses `TypeP2 -> > | , INT , INT >`.
         *
         * @param scalar The SCALAR token of the element type.
         * @param value Receives the matrix type.
         */
        void typeP2(const lexer::Token &scalar, semantic::Type &value);

        /**
         * @brief Parses `Stmts -> StmtsP`.
         *
         * @param out The outcomes of the statements.
         */
        void stmts(semantic::Outcomes &out);

        /**
         * @brief Parses `StmtsP -> Stmt StmtsP | empty`.
         *
         * @param in The outcomes of the statements before this one.
         * @param warned Whether the warning about unreachable code was already given.
         * @param out The outcomes of the statements, this one and the ones before it.
         */
        void stmtsP(semantic::Outcomes in, bool warned, semantic::Outcomes &out);

        /**
         * @brief Parses `Stmt -> Type ID = Expr ; | ID StmtP | IF ( Expr ) { Stmts } ElseIfs StmtP2
         * | FOR ( Type ID StmtP3 | UNTIL ( Expr ) { Stmts } | DO { Stmts } UNTIL ( Expr ) ; |
         * CASEOF ( Expr ) { Cases StmtP4 | RETURN Expr ; | BREAK ; | CONTINUE ;`.
         *
         * @param out How control can leave the statement.
         */
        void stmt(semantic::Outcomes &out);

        /**
         * @brief Parses `StmtP -> = Expr ; | [ Expr ] StmtP5 | ( Args ) ;`.
         *
         * @param name The identifier that begins the statement.
         */
        void stmtP(const lexer::Token &name);

        /**
         * @brief Parses `StmtP2 -> ELSE { Stmts } | empty`.
         *
         * @param out The outcomes of the else branch, or Next when there is none.
         */
        void stmtP2(semantic::Outcomes &out);

        /**
         * @brief Parses `StmtP3 -> = Expr ... Expr ) { Stmts } | IN Expr ) { Stmts }`.
         *
         * @param declared The declared type of the loop variable.
         * @param name The identifier of the loop variable.
         * @param out The outcomes of the loop.
         */
        void stmtP3(const semantic::Type &declared, const lexer::Token &name,
                    semantic::Outcomes &out);

        /**
         * @brief Parses `StmtP4 -> } | DEFAULT : Stmts }`.
         *
         * @param out The outcomes of the default arm, or Next when there is none.
         */
        void stmtP4(semantic::Outcomes &out);

        /**
         * @brief Parses `StmtP5 -> = Expr ; | [ Expr ] = Expr ;`.
         *
         * @param name The identifier of the variable that is assigned.
         * @param row The first element or row that was selected.
         */
        void stmtP5(const lexer::Token &name, const semantic::Value &row);

        /**
         * @brief Parses `ElseIfs -> ElseIfsP`.
         *
         * @param out The outcomes of the branches.
         */
        void elseIfs(semantic::Outcomes &out);

        /**
         * @brief Parses `ElseIfsP -> ELSEIF ( Expr ) { Stmts } ElseIfsP | empty`.
         *
         * @param out The outcomes of the branches.
         */
        void elseIfsP(semantic::Outcomes &out);

        /**
         * @brief Parses `Cases -> CasesP`.
         *
         * @param out The outcomes of the arms.
         */
        void cases(semantic::Outcomes &out);

        /**
         * @brief Parses `CasesP -> CASE CaseVal : Stmts CasesP | empty`.
         *
         * @param out The outcomes of the arms.
         */
        void casesP(semantic::Outcomes &out);

        /**
         * @brief Parses `CaseVal -> INT | FLOAT | STRING_LIT | BOOL_LIT | PLUSMINUS CaseValP`.
         *
         * The label is checked as soon as it is read.
         */
        void caseVal();

        /**
         * @brief Parses `CaseValP -> INT | FLOAT`.
         *
         * @param number Receives the number token.
         */
        void caseValP(const lexer::Token *&number);

        /**
         * @brief Parses `Expr -> AndExpr ExprP`.
         *
         * @param value Receives the value of the expression.
         */
        void expr(semantic::Value &value);

        /**
         * @brief Parses `ExprP -> OR AndExpr ExprP | empty`.
         *
         * @param in The value of the expression so far.
         * @param out The value of the whole expression.
         */
        void exprP(const semantic::Value &in, semantic::Value &out);

        /**
         * @brief Parses `AndExpr -> NotExpr AndExprP`.
         *
         * @param value Receives the value of the expression.
         */
        void andExpr(semantic::Value &value);

        /**
         * @brief Parses `AndExprP -> AND NotExpr AndExprP | empty`.
         *
         * @param in The value of the expression so far.
         * @param out The value of the whole expression.
         */
        void andExprP(const semantic::Value &in, semantic::Value &out);

        /**
         * @brief Parses `NotExpr -> NOT NotExpr | Comp`.
         *
         * @param value Receives the value of the expression.
         */
        void notExpr(semantic::Value &value);

        /**
         * @brief Parses `Comp -> Sum CompP`.
         *
         * @param value Receives the value of the expression.
         */
        void comp(semantic::Value &value);

        /**
         * @brief Parses `CompP -> < Sum | > Sum | <= Sum | >= Sum | IS CompP2 | empty`.
         *
         * @param in The left operand.
         * @param out The comparison, or @p in when there is none.
         */
        void compP(const semantic::Value &in, semantic::Value &out);

        /**
         * @brief Parses `CompP2 -> Sum | NOT Sum`.
         *
         * @param in The left operand.
         * @param op The `is` token.
         * @param out The comparison.
         */
        void compP2(const semantic::Value &in, const lexer::Token &op, semantic::Value &out);

        /**
         * @brief Parses `Sum -> Product SumP`.
         *
         * @param value Receives the value of the expression.
         */
        void sum(semantic::Value &value);

        /**
         * @brief Parses `SumP -> PLUSMINUS Product SumP | empty`.
         *
         * @param in The value of the sum so far.
         * @param out The value of the whole sum.
         */
        void sumP(const semantic::Value &in, semantic::Value &out);

        /**
         * @brief Parses `Product -> Operand ProductP`.
         *
         * @param value Receives the value of the expression.
         */
        void product(semantic::Value &value);

        /**
         * @brief Parses `ProductP -> STAR_SLASH_MOD Operand ProductP | .* Operand ProductP | ./
         * Operand ProductP | empty`.
         *
         * @param in The value of the product so far.
         * @param out The value of the whole product.
         */
        void productP(const semantic::Value &in, semantic::Value &out);

        /**
         * @brief Parses `Operand -> PLUSMINUS Operand | IndexedData`.
         *
         * @param value Receives the value of the operand.
         */
        void operand(semantic::Value &value);

        /**
         * @brief Parses `IndexedData -> Data IndexedDataP`.
         *
         * @param value Receives the value of the expression.
         */
        void indexedData(semantic::Value &value);

        /**
         * @brief Parses `IndexedDataP -> ' IndexedDataP | [ Expr ] IndexedDataP | empty`.
         *
         * @param in The value of the expression so far.
         * @param out The value after every transpose and subscript.
         */
        void indexedDataP(const semantic::Value &in, semantic::Value &out);

        /**
         * @brief Parses `Data -> ID DataP | INT | FLOAT | STRING_LIT | BOOL_LIT | ( Expr ) | [ Args
         * ]`.
         *
         * @param value Receives the value of the data.
         */
        void data(semantic::Value &value);

        /**
         * @brief Parses `DataP -> ( Args ) | empty`.
         *
         * @param name The identifier that was read.
         * @param out The call, or the variable when there is no call.
         */
        void dataP(const lexer::Token &name, semantic::Value &out);

        /**
         * @brief Parses `Args -> ArgList | empty`.
         *
         * @param values Receives the value of each argument, in order.
         */
        void args(std::vector<semantic::Value> &values);

        /**
         * @brief Parses `ArgList -> Expr ArgListP`.
         *
         * @param values Receives the value of each argument, in order.
         */
        void argList(std::vector<semantic::Value> &values);

        /**
         * @brief Parses `ArgListP -> , Expr ArgListP | empty`.
         *
         * @param values Receives the value of each argument, in order.
         */
        void argListP(std::vector<semantic::Value> &values);
    };

}  // namespace octac::parser
