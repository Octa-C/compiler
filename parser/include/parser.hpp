#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "actions.hpp"
#include "diagnostics.hpp"
#include "outcomes.hpp"
#include "parse_tree.hpp"
#include "token.hpp"
#include "type.hpp"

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
         * @return The parse tree, or std::nullopt when at least one syntax error was reported.
         */
        std::optional<ParseNode> parse();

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
         * @brief Consumes the next token and appends it to a node as a leaf.
         *
         * @param parent The node that receives the leaf.
         * @return The token, which stays valid for the lifetime of the parser.
         */
        const lexer::Token &consume(ParseNode &parent);

        /**
         * @brief Consumes a token of a given type, or reports a syntax error.
         *
         * @param type The required type.
         * @param parent The node that receives the leaf.
         * @return The token, which stays valid for the lifetime of the parser.
         * @throws SyntaxError If the next token has another type.
         */
        const lexer::Token &match(lexer::TokenType type, ParseNode &parent);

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
         * A deeper tree would need more stack than the parser and the destructor of the tree can
         * rely on.
         *
         * @throws SyntaxError Always.
         */
        [[noreturn]] void tooDeep();

        /**
         * @brief Consumes the next token without building a node, keeping braceDepth correct.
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
         * @brief Parses `FUNCTION ID ( Params ) -> Type { Stmts }` into a node.
         *
         * Program and ProgramP begin with these symbols, and each one adds them as its own
         * children. The parameters share one scope with the body.
         *
         * @param parent The node that receives the symbols.
         */
        void function(ParseNode &parent);

        /**
         * @brief Parses `{ Stmts }` into a node.
         *
         * The braces and the Stmts node become children of @p parent, as they are written in
         * the productions of Stmt, StmtP2, StmtP3 and ElseIfsP.
         *
         * @param parent The node that receives the symbols.
         * @param out The outcomes of the statements.
         * @param scoped Whether the statements have a scope of their own.
         * @return The closing `}`.
         */
        const lexer::Token &bracedStmts(ParseNode &parent, semantic::Outcomes &out, bool scoped);

        /**
         * @brief Parses `Program -> FUNCTION ID ( Params ) -> Type { Stmts } ProgramP`.
         *
         * @return The Program node.
         */
        ParseNode program();

        /**
         * @brief Parses `ProgramP -> FUNCTION ID ( Params ) -> Type { Stmts } ProgramP | empty`.
         *
         * @return The ProgramP node.
         */
        ParseNode programP();

        /**
         * @brief Parses `Params -> ParamList | empty`.
         *
         * @param types Receives the type of each parameter, in order.
         * @return The Params node.
         */
        ParseNode params(std::vector<semantic::Type> &types);

        /**
         * @brief Parses `ParamList -> Type ID ParamListP`.
         *
         * @param types Receives the type of each parameter, in order.
         * @return The ParamList node.
         */
        ParseNode paramList(std::vector<semantic::Type> &types);

        /**
         * @brief Parses `ParamListP -> , Type ID ParamListP | empty`.
         *
         * @param types Receives the type of each parameter, in order.
         * @return The ParamListP node.
         */
        ParseNode paramListP(std::vector<semantic::Type> &types);

        /**
         * @brief Parses `Type -> SCALAR | STRING | VECTOR < SCALAR TypeP | MATRIX < SCALAR TypeP2`.
         *
         * @param value Receives the type that was written.
         * @return The Type node.
         */
        ParseNode type(semantic::Type &value);

        /**
         * @brief Parses `TypeP -> > | , INT >`.
         *
         * @param scalar The SCALAR token of the element type.
         * @param value Receives the vector type.
         * @return The TypeP node.
         */
        ParseNode typeP(const lexer::Token &scalar, semantic::Type &value);

        /**
         * @brief Parses `TypeP2 -> > | , INT , INT >`.
         *
         * @param scalar The SCALAR token of the element type.
         * @param value Receives the matrix type.
         * @return The TypeP2 node.
         */
        ParseNode typeP2(const lexer::Token &scalar, semantic::Type &value);

        /**
         * @brief Parses `Stmts -> StmtsP`.
         *
         * @param out The outcomes of the statements.
         * @return The Stmts node.
         */
        ParseNode stmts(semantic::Outcomes &out);

        /**
         * @brief Parses `StmtsP -> Stmt StmtsP | empty`.
         *
         * @param in The outcomes of the statements before this one.
         * @param warned Whether the warning about unreachable code was already given.
         * @param out The outcomes of the statements, this one and the ones before it.
         * @return The StmtsP node.
         */
        ParseNode stmtsP(semantic::Outcomes in, bool warned, semantic::Outcomes &out);

        /**
         * @brief Parses `Stmt -> Type ID = Expr ; | ID StmtP | IF ( Expr ) { Stmts } ElseIfs StmtP2
         * | FOR ( Type ID StmtP3 | UNTIL ( Expr ) { Stmts } | DO { Stmts } UNTIL ( Expr ) ; |
         * CASEOF ( Expr ) { Cases StmtP4 | RETURN Expr ; | BREAK ; | CONTINUE ;`.
         *
         * @param out How control can leave the statement.
         * @return The Stmt node.
         */
        ParseNode stmt(semantic::Outcomes &out);

        /**
         * @brief Parses `StmtP -> = Expr ; | [ Expr ] StmtP5 | ( Args ) ;`.
         *
         * @param name The identifier that begins the statement.
         * @return The StmtP node.
         */
        ParseNode stmtP(const lexer::Token &name);

        /**
         * @brief Parses `StmtP2 -> ELSE { Stmts } | empty`.
         *
         * @param out The outcomes of the else branch, or Next when there is none.
         * @return The StmtP2 node.
         */
        ParseNode stmtP2(semantic::Outcomes &out);

        /**
         * @brief Parses `StmtP3 -> = Expr ... Expr ) { Stmts } | IN Expr ) { Stmts }`.
         *
         * @param declared The declared type of the loop variable.
         * @param name The identifier of the loop variable.
         * @param out The outcomes of the loop.
         * @return The StmtP3 node.
         */
        ParseNode stmtP3(const semantic::Type &declared, const lexer::Token &name,
                         semantic::Outcomes &out);

        /**
         * @brief Parses `StmtP4 -> } | DEFAULT : Stmts }`.
         *
         * @param out The outcomes of the default arm, or Next when there is none.
         * @return The StmtP4 node.
         */
        ParseNode stmtP4(semantic::Outcomes &out);

        /**
         * @brief Parses `StmtP5 -> = Expr ; | [ Expr ] = Expr ;`.
         *
         * @param name The identifier of the variable that is assigned.
         * @param row The type of the first element that was selected.
         * @return The StmtP5 node.
         */
        ParseNode stmtP5(const lexer::Token &name, const semantic::Type &row);

        /**
         * @brief Parses `ElseIfs -> ElseIfsP`.
         *
         * @param out The outcomes of the branches.
         * @return The ElseIfs node.
         */
        ParseNode elseIfs(semantic::Outcomes &out);

        /**
         * @brief Parses `ElseIfsP -> ELSEIF ( Expr ) { Stmts } ElseIfsP | empty`.
         *
         * @param out The outcomes of the branches.
         * @return The ElseIfsP node.
         */
        ParseNode elseIfsP(semantic::Outcomes &out);

        /**
         * @brief Parses `Cases -> CasesP`.
         *
         * @param out The outcomes of the arms.
         * @return The Cases node.
         */
        ParseNode cases(semantic::Outcomes &out);

        /**
         * @brief Parses `CasesP -> CASE CaseVal : Stmts CasesP | empty`.
         *
         * @param out The outcomes of the arms.
         * @return The CasesP node.
         */
        ParseNode casesP(semantic::Outcomes &out);

        /**
         * @brief Parses `CaseVal -> INT | FLOAT | STRING_LIT | BOOL_LIT | PLUSMINUS CaseValP`.
         *
         * The label is checked as soon as it is read.
         *
         * @return The CaseVal node.
         */
        ParseNode caseVal();

        /**
         * @brief Parses `CaseValP -> INT | FLOAT`.
         *
         * @param number Receives the number token.
         * @return The CaseValP node.
         */
        ParseNode caseValP(const lexer::Token *&number);

        /**
         * @brief Parses `Expr -> AndExpr ExprP`.
         *
         * @param value Receives the type of the expression.
         * @return The Expr node.
         */
        ParseNode expr(semantic::Type &value);

        /**
         * @brief Parses `ExprP -> OR AndExpr ExprP | empty`.
         *
         * @param in The type of the expression so far.
         * @param out The type of the whole expression.
         * @return The ExprP node.
         */
        ParseNode exprP(const semantic::Type &in, semantic::Type &out);

        /**
         * @brief Parses `AndExpr -> NotExpr AndExprP`.
         *
         * @param value Receives the type of the expression.
         * @return The AndExpr node.
         */
        ParseNode andExpr(semantic::Type &value);

        /**
         * @brief Parses `AndExprP -> AND NotExpr AndExprP | empty`.
         *
         * @param in The type of the expression so far.
         * @param out The type of the whole expression.
         * @return The AndExprP node.
         */
        ParseNode andExprP(const semantic::Type &in, semantic::Type &out);

        /**
         * @brief Parses `NotExpr -> NOT NotExpr | Comp`.
         *
         * @param value Receives the type of the expression.
         * @return The NotExpr node.
         */
        ParseNode notExpr(semantic::Type &value);

        /**
         * @brief Parses `Comp -> Sum CompP`.
         *
         * @param value Receives the type of the expression.
         * @return The Comp node.
         */
        ParseNode comp(semantic::Type &value);

        /**
         * @brief Parses `CompP -> < Sum | > Sum | <= Sum | >= Sum | IS CompP2 | empty`.
         *
         * @param in The type of the left operand.
         * @param out The type of the comparison, or @p in when there is none.
         * @return The CompP node.
         */
        ParseNode compP(const semantic::Type &in, semantic::Type &out);

        /**
         * @brief Parses `CompP2 -> Sum | NOT Sum`.
         *
         * @param in The type of the left operand.
         * @param op The `is` token.
         * @param out The type of the comparison.
         * @return The CompP2 node.
         */
        ParseNode compP2(const semantic::Type &in, const lexer::Token &op, semantic::Type &out);

        /**
         * @brief Parses `Sum -> Product SumP`.
         *
         * @param value Receives the type of the expression.
         * @return The Sum node.
         */
        ParseNode sum(semantic::Type &value);

        /**
         * @brief Parses `SumP -> PLUSMINUS Product SumP | empty`.
         *
         * @param in The type of the sum so far.
         * @param out The type of the whole sum.
         * @return The SumP node.
         */
        ParseNode sumP(const semantic::Type &in, semantic::Type &out);

        /**
         * @brief Parses `Product -> Operand ProductP`.
         *
         * @param value Receives the type of the expression.
         * @return The Product node.
         */
        ParseNode product(semantic::Type &value);

        /**
         * @brief Parses `ProductP -> STAR_SLASH_MOD Operand ProductP | .* Operand ProductP | ./
         * Operand ProductP | empty`.
         *
         * @param in The type of the product so far.
         * @param out The type of the whole product.
         * @return The ProductP node.
         */
        ParseNode productP(const semantic::Type &in, semantic::Type &out);

        /**
         * @brief Parses `Operand -> PLUSMINUS Operand | IndexedData`.
         *
         * @param value Receives the type of the operand.
         * @return The Operand node.
         */
        ParseNode operand(semantic::Type &value);

        /**
         * @brief Parses `IndexedData -> Data IndexedDataP`.
         *
         * @param value Receives the type of the expression.
         * @return The IndexedData node.
         */
        ParseNode indexedData(semantic::Type &value);

        /**
         * @brief Parses `IndexedDataP -> ' IndexedDataP | [ Expr ] IndexedDataP | empty`.
         *
         * @param in The type of the expression so far.
         * @param out The type after every transpose and subscript.
         * @return The IndexedDataP node.
         */
        ParseNode indexedDataP(const semantic::Type &in, semantic::Type &out);

        /**
         * @brief Parses `Data -> ID DataP | INT | FLOAT | STRING_LIT | BOOL_LIT | ( Expr ) | [ Args
         * ]`.
         *
         * @param value Receives the type of the data.
         * @return The Data node.
         */
        ParseNode data(semantic::Type &value);

        /**
         * @brief Parses `DataP -> ( Args ) | empty`.
         *
         * @param name The identifier that was read.
         * @param out The type of the call, or of the variable when there is no call.
         * @return The DataP node.
         */
        ParseNode dataP(const lexer::Token &name, semantic::Type &out);

        /**
         * @brief Parses `Args -> ArgList | empty`.
         *
         * @param types Receives the type of each argument, in order.
         * @return The Args node.
         */
        ParseNode args(std::vector<semantic::Type> &types);

        /**
         * @brief Parses `ArgList -> Expr ArgListP`.
         *
         * @param types Receives the type of each argument, in order.
         * @return The ArgList node.
         */
        ParseNode argList(std::vector<semantic::Type> &types);

        /**
         * @brief Parses `ArgListP -> , Expr ArgListP | empty`.
         *
         * @param types Receives the type of each argument, in order.
         * @return The ArgListP node.
         */
        ParseNode argListP(std::vector<semantic::Type> &types);
    };

}  // namespace octac::parser
