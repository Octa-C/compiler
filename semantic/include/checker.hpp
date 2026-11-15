#pragma once

#include "diagnostics.hpp"
#include "parse_tree.hpp"
#include "symbol_table.hpp"
#include "token.hpp"
#include "type.hpp"

namespace octac::semantic {

    /**
     * @brief The semantic analyzer: a second pass over the parse tree.
     *
     * There is one private function per nonterminal it needs, in the same order as the parser.
     * The tree is walked from left to right, so a name is visible only after its declaration.
     *
     * A semantic error is reported to the DiagnosticReporter and checking carries on, so one run
     * finds many errors.
     */
    class Checker {
    public:
        /**
         * @brief Creates a checker.
         *
         * @param diagnostics Receives one diagnostic for every semantic error.
         */
        explicit Checker(utils::DiagnosticReporter &diagnostics);

        /**
         * @brief Checks a whole program.
         *
         * @param program The Program node returned by Parser::parse.
         */
        void check(const parser::ParseNode &program);

    private:
        utils::DiagnosticReporter &reporter;  ///< receives semantic errors
        SymbolTable symbols;                  ///< the names visible at the current node

        /**
         * @brief Reports an error and underlines the token where it is.
         *
         * @param at The token to underline.
         * @param message What is wrong.
         */
        void error(const lexer::Token &at, const std::string &message);

        /**
         * @brief Checks one function and the functions after it.
         *
         * @param node A Program or ProgramP node. An empty ProgramP ends the program.
         */
        void function(const parser::ParseNode &node);

        /**
         * @brief Declares the parameters of a function in the scope of its body.
         *
         * @param node A Params node.
         */
        void params(const parser::ParseNode &node);

        /**
         * @brief Reads a written type.
         *
         * @param node A Type node.
         * @return The type it spells.
         */
        Type type(const parser::ParseNode &node);

        /**
         * @brief Declares a variable or parameter in the innermost scope.
         *
         * Reports an error when the innermost scope already declares the name.
         *
         * @param declared The declared type.
         * @param name The identifier token being declared.
         */
        void declare(const Type &declared, const lexer::Token &name);

        /**
         * @brief Checks that a used name has been declared.
         *
         * @param name The identifier token being used.
         */
        void use(const lexer::Token &name);

        /**
         * @brief Checks a braced block in a new scope.
         *
         * @param node The Stmts node between the braces.
         */
        void block(const parser::ParseNode &node);

        /**
         * @brief Checks a statement list in the current scope.
         *
         * @param node A Stmts node.
         */
        void stmts(const parser::ParseNode &node);

        /**
         * @brief Checks one statement.
         *
         * @param node A Stmt node.
         */
        void stmt(const parser::ParseNode &node);

        /**
         * @brief Checks the rest of a statement that starts with an identifier.
         *
         * @param name The identifier the statement starts with.
         * @param node The StmtP node after it.
         */
        void stmtP(const lexer::Token &name, const parser::ParseNode &node);

        /**
         * @brief Checks the header and body of a `for` loop.
         *
         * The bounds are checked before the loop variable is declared. The loop variable and the
         * body share one scope.
         *
         * @param declared The type of the loop variable.
         * @param name The loop variable.
         * @param node The StmtP3 node after it.
         */
        void forLoop(const Type &declared, const lexer::Token &name, const parser::ParseNode &node);

        /**
         * @brief Checks the `elseif` branches of an `if`.
         *
         * @param node An ElseIfs node.
         */
        void elseIfs(const parser::ParseNode &node);

        /**
         * @brief Checks the `case` arms of a `caseof`.
         *
         * @param node A Cases node.
         */
        void cases(const parser::ParseNode &node);

        /**
         * @brief Checks the names used in an expression.
         *
         * @param node An expression node, or any node below one.
         */
        void expr(const parser::ParseNode &node);
    };

}  // namespace octac::semantic
