#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "diagnostics.hpp"
#include "symbol_table.hpp"
#include "token.hpp"
#include "type.hpp"

namespace octac::combined {

    using semantic::Function;
    using semantic::SymbolKind;
    using semantic::SymbolTable;
    using semantic::Type;

    /// How control can leave a statement: a set of the bits below.
    using Outcomes = unsigned;
    inline constexpr Outcomes Next = 1U;       ///< control goes on to the next statement
    inline constexpr Outcomes Returns = 2U;    ///< a return leaves the function
    inline constexpr Outcomes Breaks = 4U;     ///< a break leaves the loop or caseof
    inline constexpr Outcomes Continues = 8U;  ///< a continue goes to the next iteration

    /**
     * @brief The LL(1) parser of Assignment 2 with the semantic actions inside it.
     *
     * Parsing and checking are one pass. Each function parses one nonterminal, as in the parser,
     * and runs the actions of its production at the points shown in the translation scheme. An
     * inherited attribute is a parameter, a synthesized attribute is the return value. No parse
     * tree is built.
     *
     * Semantic diagnostics are kept until the end of the input. If there was no syntax error
     * they are printed in the order they were found; otherwise they are dropped, so a program
     * with a syntax error is never half checked.
     */
    class Analyzer {
    public:
        /**
         * @param tokenStream The tokens from the scanner, ending with CompilerEof.
         * @param diagnostics Receives syntax errors, then semantic errors and warnings.
         */
        Analyzer(const std::vector<lexer::Token> &tokenStream,
                 utils::DiagnosticReporter &diagnostics);

        /**
         * @brief Parses and checks the whole program in one pass.
         *
         * @return true if there was no syntax error.
         */
        bool analyze();

    private:
        struct SyntaxError {};

        /// A semantic diagnostic, kept until it is known that there is no syntax error.
        struct Pending {
            utils::Severity severity;
            std::size_t line;
            std::size_t column;
            std::size_t length;
            std::string message;
        };

        /// A case label as written, and its type.
        struct CaseLabel {
            const lexer::Token *token;  ///< the first token of the label: a sign or a literal
            std::string text;           ///< the label as written, sign included
            Type type;                  ///< the type of the literal
            bool negative;              ///< whether a minus sign is in front of it
        };

        /// Where each case label value first appears, to find duplicates.
        struct Label {
            lexer::Token token;  ///< where the label first appears
            std::size_t length;  ///< how long it is as written
        };
        using Labels = std::map<std::string, Label>;

        // parser state, as in the parser of Assignment 2
        const std::vector<lexer::Token> &tokens;  ///< the tokens being parsed
        utils::DiagnosticReporter &reporter;      ///< receives every diagnostic
        std::size_t pos = 0;                      ///< index of the next unread token
        std::size_t errors = 0;                   ///< syntax errors reported so far
        std::size_t braceDepth = 0;               ///< `{` consumed minus `}` consumed
        std::size_t nesting = 0;                  ///< statements and expressions being parsed
        std::optional<std::size_t> lastErrorPos;  ///< token index of the last reported error

        // semantic state, the context of Section 5
        std::vector<Pending> pending;  ///< semantic diagnostics not printed yet
        SymbolTable symbols;           ///< the variables and parameters in scope
        std::unordered_map<std::string, Function> functions;  ///< functions defined so far
        lexer::Token end{};   ///< the closing brace of the last function, for a missing main
        std::string current;  ///< the name of the function being checked
        Type returnType;      ///< the return type of the function being checked
        int loops = 0;        ///< how many loops enclose the current statement
        int caseofs = 0;      ///< how many caseofs enclose the current statement

        // token handling and syntax errors
        const lexer::Token &peek() const;
        bool check(lexer::TokenType type) const;
        const lexer::Token &take();
        const lexer::Token &expect(lexer::TokenType type);
        void reportExpected(const std::string &what);
        [[noreturn]] void fail(const std::string &what);
        [[noreturn]] void tooDeep();
        void skip();
        void recoverStatement(std::size_t base);
        void recoverFunction();

        // semantic diagnostics
        void diagnose(utils::Severity severity, std::size_t line, std::size_t column,
                      std::size_t length, const std::string &message);
        void error(const lexer::Token &at, const std::string &message);
        void warning(const lexer::Token &at, const std::string &message);

        // one function per nonterminal: parse it and run its actions
        void program();
        void programP();
        void function();
        std::vector<Type> params();
        std::vector<Type> paramList();
        void paramListP(std::vector<Type> &types);
        Type type();
        Type typeP(semantic::Scalar scalar);
        Type typeP2(semantic::Scalar scalar);
        Outcomes stmts();
        Outcomes stmtsP(Outcomes in, bool warned);
        Outcomes stmt();
        void stmtP(const lexer::Token &name);
        Outcomes stmtP2();
        Outcomes stmtP3(const Type &declared, const lexer::Token &name);
        Outcomes stmtP4();
        void stmtP5(const lexer::Token &name, const Type &row);
        Outcomes elseIfsP();
        Outcomes casesP(const Type &subject, Labels &labels);
        CaseLabel caseVal();
        const lexer::Token &caseValP();
        Type expr();
        Type exprP(const Type &in);
        Type andExpr();
        Type andExprP(const Type &in);
        Type notExpr();
        Type comp();
        Type compP(const Type &in);
        Type compP2(const Type &in, const lexer::Token &op);
        Type sum();
        Type sumP(const Type &in);
        Type product();
        Type productP(const Type &in);
        Type operand();
        Type indexedData();
        Type indexedDataP(const Type &in);
        Type data();
        Type dataP(const lexer::Token &name);
        std::vector<Type> args();
        void argListP(std::vector<Type> &types);

        // braces and scopes
        Outcomes block();
        Outcomes bracedStmts();
        Outcomes scopedStmts();

        // the action symbols of Section 8
        void define(const lexer::Token &name, const Function &signature);
        std::optional<std::size_t> dimension(const lexer::Token &size);
        void declare(const Type &declared, const lexer::Token &name, SymbolKind kind);
        Type use(const lexer::Token &name);
        void convert(const Type &from, const Type &to, const lexer::Token &where,
                     const std::string &context);
        void assign(const Type &target, const lexer::Token &name, const lexer::Token &op,
                    const Type &value);
        void condition(const Type &type, const lexer::Token &keyword);
        void caseLabel(const Type &subject, const CaseLabel &label, Labels &labels);
        void checkMain();
        Type call(const lexer::Token &name, const std::vector<Type> &arguments);
        Type subscript(const Type &array, const Type &index, const lexer::Token &bracket);
        Type arrayLiteral(const lexer::Token &bracket, const std::vector<Type> &elements);
        Type literal(const lexer::Token &token);
        Type logical(const Type &left, const Type &right, const lexer::Token &op);
        Type comparison(const Type &left, const Type &right, const lexer::Token &op);
        Type arithmetic(const Type &left, const Type &right, const lexer::Token &op);
        Type invalidOperands(const Type &left, const Type &right, const lexer::Token &op);
        Type dimensionMismatch(const Type &left, const Type &right, const lexer::Token &op);
    };

}  // namespace octac::combined
