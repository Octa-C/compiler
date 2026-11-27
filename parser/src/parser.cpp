#include "parser.hpp"

#include <algorithm>
#include <string>

namespace octac::parser {

    using lexer::Token;
    using lexer::TokenType;
    using semantic::Outcomes;
    using semantic::Type;

    namespace {

        /// The most statements and expressions that may be open at once.
        constexpr std::size_t kMaxNesting = 1000;

        /**
         * @brief Counts one more open statement or expression while it is in scope.
         */
        class NestingGuard {
        public:
            explicit NestingGuard(std::size_t &depth) : counter(depth) {
                ++counter;
            }
            ~NestingGuard() {
                --counter;
            }
            NestingGuard(const NestingGuard &) = delete;
            NestingGuard &operator=(const NestingGuard &) = delete;

        private:
            std::size_t &counter;
        };

        /**
         * @brief Opens a scope when it is made and closes it when it goes away, so a scope is
         *        closed even when a syntax error leaves the production early.
         */
        class ScopeGuard {
        public:
            explicit ScopeGuard(semantic::Actions &target) : actions(target) {
                actions.enterScope();
            }
            ~ScopeGuard() {
                actions.exitScope();
            }
            ScopeGuard(const ScopeGuard &) = delete;
            ScopeGuard &operator=(const ScopeGuard &) = delete;

        private:
            semantic::Actions &actions;
        };

        /**
         * @brief Enters a loop body when it is made and leaves it when it goes away.
         */
        class LoopGuard {
        public:
            explicit LoopGuard(semantic::Actions &target) : actions(target) {
                actions.enterLoop();
            }
            ~LoopGuard() {
                actions.exitLoop();
            }
            LoopGuard(const LoopGuard &) = delete;
            LoopGuard &operator=(const LoopGuard &) = delete;

        private:
            semantic::Actions &actions;
        };

        /**
         * @brief Enters the arms of a caseof when it is made and leaves them when it goes away.
         */
        class CaseofGuard {
        public:
            CaseofGuard(semantic::Actions &target, const Type &subject) : actions(target) {
                actions.enterCaseof(subject);
            }
            ~CaseofGuard() {
                actions.exitCaseof();
            }
            CaseofGuard(const CaseofGuard &) = delete;
            CaseofGuard &operator=(const CaseofGuard &) = delete;

        private:
            semantic::Actions &actions;
        };

        /**
         * @brief Tells whether a token type can begin a Type.
         *
         * @param type The type of the next token.
         * @return true for the tokens in FIRST(Type): a scalar type, `string`, `vector` and
         *         `matrix`.
         */
        bool startsType(TokenType type) {
            switch (type) {
            case TokenType::Scalar:
            case TokenType::String:
            case TokenType::Vector:
            case TokenType::Matrix: return true;
            default:                return false;
            }
        }

        /**
         * @brief Tells whether a token type can begin a Stmt.
         *
         * @param type The type of the next token.
         * @return true for the tokens in FIRST(Stmt): an identifier, a statement keyword or a
         *         token in FIRST(Type).
         */
        bool startsStatement(TokenType type) {
            switch (type) {
            case TokenType::Identifier:
            case TokenType::If:
            case TokenType::For:
            case TokenType::Until:
            case TokenType::Do:
            case TokenType::CaseOf:
            case TokenType::Return:
            case TokenType::Break:
            case TokenType::Continue:   return true;
            default:                    return startsType(type);
            }
        }

        /**
         * @brief Tells whether a token type can begin an Expr.
         *
         * @param type The type of the next token.
         * @return true for the tokens in FIRST(Expr).
         */
        bool startsExpression(TokenType type) {
            switch (type) {
            case TokenType::Not:
            case TokenType::LParen:
            case TokenType::LBracket:
            case TokenType::PlusMinus:
            case TokenType::Identifier:
            case TokenType::BoolLit:
            case TokenType::Int:
            case TokenType::Float:
            case TokenType::StringLit:  return true;
            default:                    return false;
            }
        }

        /**
         * @brief Tells whether a token type can follow a list of statements.
         *
         * @param type The type of the next token.
         * @return true for `}`, `case`, `default`, `function` and the end of input.
         */
        bool endsStatements(TokenType type) {
            switch (type) {
            case TokenType::RBrace:
            case TokenType::Case:
            case TokenType::Default:
            case TokenType::Function:
            case TokenType::CompilerEof: return true;
            default:                     return false;
            }
        }

        /**
         * @brief Tells whether error recovery should stop in front of a token type.
         *
         * Recovery stops at the start of a statement, and at `case` and `default`. An identifier
         * does not stop it, because a broken statement is likely to contain one.
         *
         * @param type The type of the next token.
         * @return true if skipping should stop before the token.
         */
        bool isRecoveryPoint(TokenType type) {
            switch (type) {
            case TokenType::Case:
            case TokenType::Default:    return true;
            case TokenType::Identifier: return false;
            default:                    return startsStatement(type);
            }
        }

        /**
         * @brief Describes a token for the "but found" part of an error message.
         *
         * @param token The token that was found.
         * @return "end of input" for the end of input, otherwise the lexeme in single quotes.
         */
        std::string describeFound(const Token &token) {
            if (token.type == TokenType::CompilerEof) {
                return "end of input";
            }
            return "'" + token.value + "'";
        }

    }  // namespace

    Parser::Parser(const std::vector<Token> &tokenStream, utils::DiagnosticReporter &diagnostics,
                   semantic::Actions &semanticActions)
        : tokens(tokenStream), reporter(diagnostics), actions(semanticActions) {
    }

    const Token &Parser::peek() const {
        return tokens[std::min(pos, tokens.size() - 1)];
    }

    bool Parser::check(TokenType type) const {
        return peek().type == type;
    }

    const Token &Parser::consume(ParseNode &parent) {
        const Token &token = peek();
        parent.children.emplace_back(token);
        skip();
        return token;
    }

    const Token &Parser::match(TokenType type, ParseNode &parent) {
        if (!check(type)) {
            fail(lexer::tokenTypeDescription(type));
        }
        return consume(parent);
    }

    void Parser::reportExpected(const std::string &what) {
        ++errors;
        actions.syntaxError();
        if (lastErrorPos == pos) {
            return;
        }
        lastErrorPos = pos;
        const Token &found = peek();
        reporter.error(found.line, found.column, std::max<std::size_t>(found.value.size(), 1),
                       "expected " + what + " but found " + describeFound(found));
    }

    void Parser::fail(const std::string &what) {
        reportExpected(what);
        throw SyntaxError{};
    }

    void Parser::tooDeep() {
        ++errors;
        actions.syntaxError();
        const Token &found = peek();
        reporter.error(found.line, found.column, std::max<std::size_t>(found.value.size(), 1),
                       "nesting is too deep (more than " + std::to_string(kMaxNesting) +
                           " levels)");
        throw SyntaxError{};
    }

    void Parser::skip() {
        if (check(TokenType::LBrace)) {
            ++braceDepth;
        } else if (check(TokenType::RBrace) && braceDepth > 0) {
            --braceDepth;
        }
        if (pos < tokens.size() - 1) {
            ++pos;
        }
    }

    void Parser::recoverStatement(std::size_t base) {
        while (!check(TokenType::CompilerEof) && !check(TokenType::Function)) {
            const TokenType type = peek().type;
            if (braceDepth <= base) {
                if (type == TokenType::Semicolon) {
                    skip();
                    return;
                }
                if (type == TokenType::RBrace || isRecoveryPoint(type)) {
                    return;
                }
            }
            const bool closesBlock = type == TokenType::RBrace && braceDepth == base + 1;
            skip();
            if (closesBlock) {
                return;
            }
        }
    }

    void Parser::recoverFunction() {
        while (!check(TokenType::Function) && !check(TokenType::CompilerEof)) {
            skip();
        }
        braceDepth = 0;
    }

    std::optional<ParseNode> Parser::parse() {
        ParseNode root = program();
        if (errors > 0) {
            return std::nullopt;
        }
        return root;
    }

    // FUNCTION ID ( {@enterScope} Params ) -> Type {@defineFunction} '{' Stmts '}' {@exitScope}
    //   {@endFunction}
    void Parser::function(ParseNode &parent) {
        actions.beginFunction();
        match(TokenType::Function, parent);
        const Token &name = match(TokenType::Identifier, parent);
        match(TokenType::LParen, parent);
        Outcomes body = 0;
        const Token *closing = nullptr;
        {
            const ScopeGuard scope(actions);
            std::vector<Type> types;
            parent.children.push_back(params(types));
            match(TokenType::RParen, parent);
            match(TokenType::Arrow, parent);
            Type result;
            parent.children.push_back(type(result));
            // defined before the body is read, so that the function can call itself
            actions.defineFunction(name, types, result);
            closing = &bracedStmts(parent, body, false);
        }
        actions.endFunction(name, *closing, body);
    }

    const Token &Parser::bracedStmts(ParseNode &parent, Outcomes &out, bool scoped) {
        match(TokenType::LBrace, parent);
        {
            std::optional<ScopeGuard> scope;
            if (scoped) {
                scope.emplace(actions);
            }
            parent.children.push_back(stmts(out));
        }
        return match(TokenType::RBrace, parent);
    }

    ParseNode Parser::program() {
        ParseNode node(NonTerminal::Program);
        try {
            function(node);
        } catch (const SyntaxError &) {
            recoverFunction();
        }
        node.children.push_back(programP());
        actions.endProgram();
        return node;
    }

    ParseNode Parser::programP() {
        ParseNode node(NonTerminal::ProgramP);
        if (!check(TokenType::Function) && !check(TokenType::CompilerEof)) {
            reportExpected("'function' or end of input");
            recoverFunction();
        }
        if (check(TokenType::Function)) {
            try {
                function(node);
            } catch (const SyntaxError &) {
                recoverFunction();
            }
            node.children.push_back(programP());
        }
        return node;
    }

    ParseNode Parser::params(std::vector<Type> &types) {
        ParseNode node(NonTerminal::Params);
        if (startsType(peek().type)) {
            node.children.push_back(paramList(types));
        }
        return node;
    }

    // ParamList -> Type ID {@declareParameter} ParamListP
    ParseNode Parser::paramList(std::vector<Type> &types) {
        ParseNode node(NonTerminal::ParamList);
        Type declared;
        node.children.push_back(type(declared));
        const Token &name = match(TokenType::Identifier, node);
        types.push_back(actions.declareParameter(declared, name));
        node.children.push_back(paramListP(types));
        return node;
    }

    // ParamListP -> , Type ID {@declareParameter} ParamListP | empty
    ParseNode Parser::paramListP(std::vector<Type> &types) {
        ParseNode node(NonTerminal::ParamListP);
        if (check(TokenType::Comma)) {
            consume(node);
            Type declared;
            node.children.push_back(type(declared));
            const Token &name = match(TokenType::Identifier, node);
            types.push_back(actions.declareParameter(declared, name));
            node.children.push_back(paramListP(types));
        }
        return node;
    }

    ParseNode Parser::type(Type &value) {
        ParseNode node(NonTerminal::Type);
        switch (peek().type) {
        case TokenType::Scalar: value = actions.makeScalar(consume(node)); break;
        case TokenType::String:
            consume(node);
            value = actions.makeString();
            break;
        case TokenType::Vector: {
            consume(node);
            match(TokenType::Less, node);
            const Token &scalar = match(TokenType::Scalar, node);
            node.children.push_back(typeP(scalar, value));
            break;
        }
        case TokenType::Matrix: {
            consume(node);
            match(TokenType::Less, node);
            const Token &scalar = match(TokenType::Scalar, node);
            node.children.push_back(typeP2(scalar, value));
            break;
        }
        default: fail("a type");
        }
        return node;
    }

    // TypeP -> > | , INT {@makeVector} >
    ParseNode Parser::typeP(const Token &scalar, Type &value) {
        ParseNode node(NonTerminal::TypeP);
        switch (peek().type) {
        case TokenType::Greater:
            consume(node);
            value = actions.makeVector(scalar, nullptr);
            break;
        case TokenType::Comma: {
            consume(node);
            const Token &size = match(TokenType::Int, node);
            value = actions.makeVector(scalar, &size);
            match(TokenType::Greater, node);
            break;
        }
        default: fail("'>' or ','");
        }
        return node;
    }

    // TypeP2 -> > | , INT , INT {@makeMatrix} >
    ParseNode Parser::typeP2(const Token &scalar, Type &value) {
        ParseNode node(NonTerminal::TypeP2);
        switch (peek().type) {
        case TokenType::Greater:
            consume(node);
            value = actions.makeMatrix(scalar, nullptr, nullptr);
            break;
        case TokenType::Comma: {
            consume(node);
            const Token &rows = match(TokenType::Int, node);
            match(TokenType::Comma, node);
            const Token &cols = match(TokenType::Int, node);
            value = actions.makeMatrix(scalar, &rows, &cols);
            match(TokenType::Greater, node);
            break;
        }
        default: fail("'>' or ','");
        }
        return node;
    }

    // Stmts -> {StmtsP.in = Next} StmtsP
    ParseNode Parser::stmts(Outcomes &out) {
        ParseNode node(NonTerminal::Stmts);
        node.children.push_back(stmtsP(semantic::Next, false, out));
        return node;
    }

    // StmtsP -> {@unreachable} Stmt {StmtsP1.in = sequence(StmtsP.in, Stmt.out)} StmtsP1 | empty
    // `warned` gives one warning for a whole stretch of unreachable statements.
    ParseNode Parser::stmtsP(Outcomes in, bool warned, Outcomes &out) {
        ParseNode node(NonTerminal::StmtsP);
        if (startsStatement(peek().type)) {
            const std::size_t base = braceDepth;
            if ((in & semantic::Next) == 0 && !warned) {
                actions.unreachable(peek());
                warned = true;
            }
            Outcomes result = in;
            try {
                Outcomes statement = 0;
                node.children.push_back(stmt(statement));
                result = semantic::sequence(in, statement);
            } catch (const SyntaxError &) {
                recoverStatement(base);
            }
            node.children.push_back(stmtsP(result, warned, out));
        } else if (!endsStatements(peek().type)) {
            reportExpected("a statement or '}'");
            recoverStatement(braceDepth);
            node.children.push_back(stmtsP(in, warned, out));
        } else {
            out = in;
        }
        return node;
    }

    ParseNode Parser::stmt(Outcomes &out) {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        ParseNode node(NonTerminal::Stmt);
        switch (peek().type) {
        case TokenType::Scalar:
        case TokenType::String:
        case TokenType::Vector:
        case TokenType::Matrix: {
            // Type ID = Expr {@initialize} ;
            Type declared;
            node.children.push_back(type(declared));
            const Token &name = match(TokenType::Identifier, node);
            const Token &op = match(TokenType::Assignment, node);
            Type value;
            node.children.push_back(expr(value));
            actions.initialize(declared, name, op, value);
            match(TokenType::Semicolon, node);
            out = semantic::Next;
            break;
        }
        case TokenType::Identifier: {
            const Token &name = consume(node);
            node.children.push_back(stmtP(name));
            out = semantic::Next;
            break;
        }
        case TokenType::If: {  // IF ( Expr {@condition} ) Block ElseIfs StmtP2
            const Token &keyword = consume(node);
            match(TokenType::LParen, node);
            Type condition;
            node.children.push_back(expr(condition));
            actions.condition(condition, keyword);
            match(TokenType::RParen, node);
            Outcomes branch = 0;
            bracedStmts(node, branch, true);
            Outcomes elseIfBranches = 0;
            node.children.push_back(elseIfs(elseIfBranches));
            Outcomes elseBranch = 0;
            node.children.push_back(stmtP2(elseBranch));
            out = branch | elseIfBranches | elseBranch;
            break;
        }
        case TokenType::For:
            consume(node);
            match(TokenType::LParen, node);
            {
                Type declared;
                node.children.push_back(type(declared));
                const Token &name = match(TokenType::Identifier, node);
                node.children.push_back(stmtP3(declared, name, out));
            }
            break;
        case TokenType::Until: {  // UNTIL ( Expr {@condition} ) {@enterLoop} Block {@exitLoop}
            const Token &keyword = consume(node);
            match(TokenType::LParen, node);
            Type condition;
            node.children.push_back(expr(condition));
            actions.condition(condition, keyword);
            match(TokenType::RParen, node);
            const LoopGuard loop(actions);
            Outcomes body = 0;
            bracedStmts(node, body, true);
            out = semantic::testedFirst(body);
            break;
        }
        case TokenType::Do: {  // DO {@enterLoop} Block {@exitLoop} UNTIL ( Expr {@condition} ) ;
            consume(node);
            Outcomes body = 0;
            {
                const LoopGuard loop(actions);
                bracedStmts(node, body, true);
            }
            const Token &until = match(TokenType::Until, node);
            match(TokenType::LParen, node);
            Type condition;
            node.children.push_back(expr(condition));
            actions.condition(condition, until);
            match(TokenType::RParen, node);
            match(TokenType::Semicolon, node);
            out = semantic::testedLast(body);
            break;
        }
        case TokenType::CaseOf: {  // CASEOF ( Expr {@caseSubject} ) { {@enterCaseof} Cases StmtP4
            const Token &keyword = consume(node);
            match(TokenType::LParen, node);
            Type subject;
            node.children.push_back(expr(subject));
            subject = actions.caseSubject(subject, keyword);
            match(TokenType::RParen, node);
            match(TokenType::LBrace, node);
            const CaseofGuard caseof(actions, subject);
            Outcomes arms = 0;
            node.children.push_back(cases(arms));
            Outcomes last = 0;
            node.children.push_back(stmtP4(last));
            out = arms | last;
            break;
        }
        case TokenType::Return: {  // RETURN Expr {@returnStatement} ;
            const Token &keyword = consume(node);
            Type value;
            node.children.push_back(expr(value));
            actions.returnStatement(value, keyword);
            match(TokenType::Semicolon, node);
            out = semantic::Returns;
            break;
        }
        case TokenType::Break: {  // BREAK ;
            const Token &keyword = consume(node);
            match(TokenType::Semicolon, node);
            out = actions.breakStatement(keyword);
            break;
        }
        case TokenType::Continue: {  // CONTINUE ;
            const Token &keyword = consume(node);
            match(TokenType::Semicolon, node);
            out = actions.continueStatement(keyword);
            break;
        }
        default: fail("a statement");
        }
        return node;
    }

    // StmtP -> = Expr {@assign} ; | [ Expr ] {@subscript} StmtP5 | ( Args ) {@call} ;
    ParseNode Parser::stmtP(const Token &name) {
        ParseNode node(NonTerminal::StmtP);
        switch (peek().type) {
        case TokenType::Assignment: {
            const Type target = actions.use(name);
            const Token &op = consume(node);
            Type value;
            node.children.push_back(expr(value));
            actions.assign(target, name, op, value);
            match(TokenType::Semicolon, node);
            break;
        }
        case TokenType::LBracket: {
            const Type target = actions.use(name);
            const Token &bracket = consume(node);
            Type index;
            node.children.push_back(expr(index));
            const Type row = actions.subscript(target, index, bracket);
            match(TokenType::RBracket, node);
            node.children.push_back(stmtP5(name, row));
            break;
        }
        case TokenType::LParen: {
            consume(node);
            std::vector<Type> arguments;
            node.children.push_back(args(arguments));
            match(TokenType::RParen, node);
            actions.call(name, arguments);
            match(TokenType::Semicolon, node);
            break;
        }
        default: fail("'(', '[' or an assignment operator");
        }
        return node;
    }

    ParseNode Parser::stmtP2(Outcomes &out) {
        ParseNode node(NonTerminal::StmtP2);
        if (check(TokenType::Else)) {
            consume(node);
            bracedStmts(node, out, true);
        } else {
            out = semantic::Next;  // no else: the condition can be false
        }
        return node;
    }

    // StmtP3 -> = Expr ... Expr ) {@forBounds} Body | IN Expr ) {@forElements} Body
    // The loop variable and the body share one scope.
    ParseNode Parser::stmtP3(const Type &declared, const Token &name, Outcomes &out) {
        ParseNode node(NonTerminal::StmtP3);
        const ScopeGuard scope(actions);
        Type loopType = declared;
        switch (peek().type) {
        case TokenType::Assignment: {
            const Token &op = consume(node);
            Type first;
            node.children.push_back(expr(first));
            const Token &ellipsis = match(TokenType::Ellipsis, node);
            Type last;
            node.children.push_back(expr(last));
            loopType = actions.forBounds(declared, name, op, first, ellipsis, last);
            match(TokenType::RParen, node);
            break;
        }
        case TokenType::In: {
            const Token &in = consume(node);
            Type collection;
            node.children.push_back(expr(collection));
            loopType = actions.forElements(declared, name, in, collection);
            match(TokenType::RParen, node);
            break;
        }
        default: fail("an assignment operator or 'in'");
        }
        actions.declareLoopVariable(loopType, name);
        const LoopGuard loop(actions);
        Outcomes body = 0;
        bracedStmts(node, body, false);
        out = semantic::testedFirst(body);
        return node;
    }

    // StmtP4 -> } | DEFAULT : {@enterScope} Stmts {@exitScope} }
    ParseNode Parser::stmtP4(Outcomes &out) {
        ParseNode node(NonTerminal::StmtP4);
        switch (peek().type) {
        case TokenType::RBrace:
            consume(node);
            out = semantic::Next;  // no default: no arm may match
            break;
        case TokenType::Default: {
            consume(node);
            match(TokenType::Colon, node);
            Outcomes arm = 0;
            {
                const ScopeGuard scope(actions);
                node.children.push_back(stmts(arm));
            }
            match(TokenType::RBrace, node);
            out = semantic::leaveArm(arm);
            break;
        }
        default: fail("'default' or '}'");
        }
        return node;
    }

    // StmtP5 -> = Expr {@assign} ; | [ Expr ] {@subscript} = Expr {@assign} ;
    ParseNode Parser::stmtP5(const Token &name, const Type &row) {
        ParseNode node(NonTerminal::StmtP5);
        switch (peek().type) {
        case TokenType::Assignment: {
            const Token &op = consume(node);
            Type value;
            node.children.push_back(expr(value));
            actions.assign(row, name, op, value);
            match(TokenType::Semicolon, node);
            break;
        }
        case TokenType::LBracket: {
            const Token &bracket = consume(node);
            Type index;
            node.children.push_back(expr(index));
            const Type cell = actions.subscript(row, index, bracket);
            match(TokenType::RBracket, node);
            const Token &op = match(TokenType::Assignment, node);
            Type value;
            node.children.push_back(expr(value));
            actions.assign(cell, name, op, value);
            match(TokenType::Semicolon, node);
            break;
        }
        default: fail("an assignment operator or '['");
        }
        return node;
    }

    ParseNode Parser::elseIfs(Outcomes &out) {
        ParseNode node(NonTerminal::ElseIfs);
        node.children.push_back(elseIfsP(out));
        return node;
    }

    // ElseIfsP -> ELSEIF ( Expr {@condition} ) Block ElseIfsP | empty
    ParseNode Parser::elseIfsP(Outcomes &out) {
        ParseNode node(NonTerminal::ElseIfsP);
        if (check(TokenType::ElseIf)) {
            const Token &keyword = consume(node);
            match(TokenType::LParen, node);
            Type condition;
            node.children.push_back(expr(condition));
            actions.condition(condition, keyword);
            match(TokenType::RParen, node);
            Outcomes branch = 0;
            bracedStmts(node, branch, true);
            Outcomes rest = 0;
            node.children.push_back(elseIfsP(rest));
            out = branch | rest;
        } else {
            out = 0;
        }
        return node;
    }

    ParseNode Parser::cases(Outcomes &out) {
        ParseNode node(NonTerminal::Cases);
        node.children.push_back(casesP(out));
        return node;
    }

    // CasesP -> CASE CaseVal {@caseLabel} : {@enterScope} Stmts {@exitScope} CasesP | empty
    ParseNode Parser::casesP(Outcomes &out) {
        ParseNode node(NonTerminal::CasesP);
        if (check(TokenType::Case)) {
            consume(node);
            node.children.push_back(caseVal());
            match(TokenType::Colon, node);
            Outcomes arm = 0;
            {
                const ScopeGuard scope(actions);
                node.children.push_back(stmts(arm));
            }
            Outcomes rest = 0;
            node.children.push_back(casesP(rest));
            out = semantic::leaveArm(arm) | rest;
        } else {
            out = 0;
        }
        return node;
    }

    ParseNode Parser::caseVal() {
        ParseNode node(NonTerminal::CaseVal);
        switch (peek().type) {
        case TokenType::Int:
        case TokenType::Float:
        case TokenType::StringLit:
        case TokenType::BoolLit:   actions.caseLabel(consume(node), nullptr); break;
        case TokenType::PlusMinus: {
            const Token &sign = consume(node);
            const Token *number = nullptr;
            node.children.push_back(caseValP(number));
            actions.caseLabel(sign, number);
            break;
        }
        default: fail("a case value");
        }
        return node;
    }

    ParseNode Parser::caseValP(const Token *&number) {
        ParseNode node(NonTerminal::CaseValP);
        if (check(TokenType::Int) || check(TokenType::Float)) {
            number = &consume(node);
        } else {
            fail("an integer or float literal");
        }
        return node;
    }

    // Expr -> AndExpr {ExprP.in = AndExpr.type} ExprP
    ParseNode Parser::expr(Type &value) {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        ParseNode node(NonTerminal::Expr);
        Type left;
        node.children.push_back(andExpr(left));
        node.children.push_back(exprP(left, value));
        return node;
    }

    // ExprP -> OR AndExpr {ExprP1.in = @logical(ExprP.in, AndExpr.type)} ExprP1 | empty
    ParseNode Parser::exprP(const Type &in, Type &out) {
        ParseNode node(NonTerminal::ExprP);
        if (check(TokenType::Or)) {
            const Token &op = consume(node);
            Type right;
            node.children.push_back(andExpr(right));
            const Type combined = actions.logical(in, right, op);
            node.children.push_back(exprP(combined, out));
        } else {
            out = in;
        }
        return node;
    }

    ParseNode Parser::andExpr(Type &value) {
        ParseNode node(NonTerminal::AndExpr);
        Type left;
        node.children.push_back(notExpr(left));
        node.children.push_back(andExprP(left, value));
        return node;
    }

    // AndExprP -> AND NotExpr {AndExprP1.in = @logical(AndExprP.in, NotExpr.type)} AndExprP1 |
    // empty
    ParseNode Parser::andExprP(const Type &in, Type &out) {
        ParseNode node(NonTerminal::AndExprP);
        if (check(TokenType::And)) {
            const Token &op = consume(node);
            Type right;
            node.children.push_back(notExpr(right));
            const Type combined = actions.logical(in, right, op);
            node.children.push_back(andExprP(combined, out));
        } else {
            out = in;
        }
        return node;
    }

    // NotExpr -> NOT NotExpr1 {@logicalNot} | Comp
    ParseNode Parser::notExpr(Type &value) {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        ParseNode node(NonTerminal::NotExpr);
        if (check(TokenType::Not)) {
            const Token &op = consume(node);
            Type operand;
            node.children.push_back(notExpr(operand));
            value = actions.logicalNot(operand, op);
        } else {
            node.children.push_back(comp(value));
        }
        return node;
    }

    ParseNode Parser::comp(Type &value) {
        ParseNode node(NonTerminal::Comp);
        Type left;
        node.children.push_back(sum(left));
        node.children.push_back(compP(left, value));
        return node;
    }

    // CompP -> < Sum {@comparison} | > Sum | <= Sum | >= Sum | IS CompP2 | empty
    ParseNode Parser::compP(const Type &in, Type &out) {
        ParseNode node(NonTerminal::CompP);
        switch (peek().type) {
        case TokenType::Less:
        case TokenType::Greater:
        case TokenType::LessEq:
        case TokenType::GreaterEq: {
            const Token &op = consume(node);
            Type right;
            node.children.push_back(sum(right));
            out = actions.comparison(in, right, op);
            break;
        }
        case TokenType::Is: {
            const Token &op = consume(node);
            node.children.push_back(compP2(in, op, out));
            break;
        }
        default: out = in; break;
        }
        return node;
    }

    // CompP2 -> Sum {@comparison} | NOT Sum {@comparison}
    ParseNode Parser::compP2(const Type &in, const Token &op, Type &out) {
        ParseNode node(NonTerminal::CompP2);
        if (check(TokenType::Not)) {
            consume(node);
        }
        Type right;
        node.children.push_back(sum(right));
        out = actions.comparison(in, right, op);
        return node;
    }

    ParseNode Parser::sum(Type &value) {
        ParseNode node(NonTerminal::Sum);
        Type left;
        node.children.push_back(product(left));
        node.children.push_back(sumP(left, value));
        return node;
    }

    // SumP -> PLUSMINUS Product {SumP1.in = @arithmetic(SumP.in, Product.type)} SumP1 | empty
    ParseNode Parser::sumP(const Type &in, Type &out) {
        ParseNode node(NonTerminal::SumP);
        if (check(TokenType::PlusMinus)) {
            const Token &op = consume(node);
            Type right;
            node.children.push_back(product(right));
            const Type combined = actions.arithmetic(in, right, op);
            node.children.push_back(sumP(combined, out));
        } else {
            out = in;
        }
        return node;
    }

    ParseNode Parser::product(Type &value) {
        ParseNode node(NonTerminal::Product);
        Type left;
        node.children.push_back(operand(left));
        node.children.push_back(productP(left, value));
        return node;
    }

    // ProductP -> STAR_SLASH_MOD Operand {ProductP1.in = @arithmetic(...)} ProductP1
    //           | .* Operand ... | ./ Operand ... | empty
    ParseNode Parser::productP(const Type &in, Type &out) {
        ParseNode node(NonTerminal::ProductP);
        switch (peek().type) {
        case TokenType::StarSlashMod:
        case TokenType::DotStar:
        case TokenType::DotSlash:     {
            const Token &op = consume(node);
            Type right;
            node.children.push_back(operand(right));
            const Type combined = actions.arithmetic(in, right, op);
            node.children.push_back(productP(combined, out));
            break;
        }
        default: out = in; break;
        }
        return node;
    }

    // Operand -> PLUSMINUS Operand1 {@sign} | IndexedData
    ParseNode Parser::operand(Type &value) {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        ParseNode node(NonTerminal::Operand);
        if (check(TokenType::PlusMinus)) {
            const Token &op = consume(node);
            Type inner;
            node.children.push_back(operand(inner));
            value = actions.sign(inner, op);
        } else {
            node.children.push_back(indexedData(value));
        }
        return node;
    }

    ParseNode Parser::indexedData(Type &value) {
        ParseNode node(NonTerminal::IndexedData);
        Type left;
        node.children.push_back(data(left));
        node.children.push_back(indexedDataP(left, value));
        return node;
    }

    // IndexedDataP -> ' {@transpose} IndexedDataP1 | [ Expr ] {@subscript} IndexedDataP1 | empty
    ParseNode Parser::indexedDataP(const Type &in, Type &out) {
        ParseNode node(NonTerminal::IndexedDataP);
        switch (peek().type) {
        case TokenType::Transpose: {
            const Token &op = consume(node);
            const Type transposed = actions.transpose(in, op);
            node.children.push_back(indexedDataP(transposed, out));
            break;
        }
        case TokenType::LBracket: {
            const Token &bracket = consume(node);
            Type index;
            node.children.push_back(expr(index));
            const Type element = actions.subscript(in, index, bracket);
            match(TokenType::RBracket, node);
            node.children.push_back(indexedDataP(element, out));
            break;
        }
        default: out = in; break;
        }
        return node;
    }

    // Data -> ID {DataP.name = ID} DataP | INT | FLOAT | STRING_LIT | BOOL_LIT | ( Expr )
    //       | [ Args ] {@arrayLiteral}
    ParseNode Parser::data(Type &value) {
        ParseNode node(NonTerminal::Data);
        switch (peek().type) {
        case TokenType::Identifier: {
            const Token &name = consume(node);
            node.children.push_back(dataP(name, value));
            break;
        }
        case TokenType::Int:
        case TokenType::Float:
        case TokenType::StringLit:
        case TokenType::BoolLit:   value = actions.literal(consume(node)); break;
        case TokenType::LParen:
            consume(node);
            node.children.push_back(expr(value));
            match(TokenType::RParen, node);
            break;
        case TokenType::LBracket: {
            const Token &bracket = consume(node);
            std::vector<Type> elements;
            node.children.push_back(args(elements));
            match(TokenType::RBracket, node);
            value = actions.arrayLiteral(bracket, elements);
            break;
        }
        default: fail("an expression");
        }
        return node;
    }

    // DataP -> ( Args ) {@call} | empty {@use}
    ParseNode Parser::dataP(const Token &name, Type &out) {
        ParseNode node(NonTerminal::DataP);
        if (check(TokenType::LParen)) {
            consume(node);
            std::vector<Type> arguments;
            node.children.push_back(args(arguments));
            match(TokenType::RParen, node);
            out = actions.call(name, arguments);
        } else {
            out = actions.use(name);
        }
        return node;
    }

    ParseNode Parser::args(std::vector<Type> &types) {
        ParseNode node(NonTerminal::Args);
        if (startsExpression(peek().type)) {
            node.children.push_back(argList(types));
        }
        return node;
    }

    ParseNode Parser::argList(std::vector<Type> &types) {
        ParseNode node(NonTerminal::ArgList);
        Type first;
        node.children.push_back(expr(first));
        types.push_back(first);
        node.children.push_back(argListP(types));
        return node;
    }

    ParseNode Parser::argListP(std::vector<Type> &types) {
        ParseNode node(NonTerminal::ArgListP);
        if (check(TokenType::Comma)) {
            consume(node);
            Type next;
            node.children.push_back(expr(next));
            types.push_back(next);
            node.children.push_back(argListP(types));
        }
        return node;
    }

}  // namespace octac::parser
