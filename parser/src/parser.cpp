#include "parser.hpp"

#include <algorithm>
#include <string>

namespace octac::parser {

    using lexer::Token;
    using lexer::TokenType;
    using semantic::Outcomes;
    using semantic::Type;
    using semantic::Value;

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
         * @brief Enters a loop when it is made and leaves it when it goes away.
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
            CaseofGuard(semantic::Actions &target, const Value &subject) : actions(target) {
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

    const Token &Parser::consume() {
        const Token &token = peek();
        skip();
        return token;
    }

    const Token &Parser::match(TokenType type) {
        if (!check(type)) {
            fail(lexer::tokenTypeDescription(type));
        }
        return consume();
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

    bool Parser::parse() {
        program();
        return errors == 0;
    }

    // FUNCTION ID ( {@enterScope} Params ) -> Type {@defineFunction} '{' Stmts '}' {@exitScope}
    //   {@endFunction}
    void Parser::function() {
        actions.beginFunction();
        match(TokenType::Function);
        const Token &name = match(TokenType::Identifier);
        match(TokenType::LParen);
        Outcomes body = 0;
        const Token *closing = nullptr;
        {
            const ScopeGuard scope(actions);
            std::vector<Type> types;
            params(types);
            match(TokenType::RParen);
            match(TokenType::Arrow);
            Type result;
            type(result);
            // defined before the body is read, so that the function can call itself
            actions.defineFunction(name, types, result);
            closing = &bracedStmts(body, false);
        }
        actions.endFunction(name, *closing, body);
    }

    const Token &Parser::bracedStmts(Outcomes &out, bool scoped) {
        match(TokenType::LBrace);
        {
            std::optional<ScopeGuard> scope;
            if (scoped) {
                scope.emplace(actions);
            }
            stmts(out);
        }
        return match(TokenType::RBrace);
    }

    void Parser::program() {
        try {
            function();
        } catch (const SyntaxError &) {
            recoverFunction();
        }
        programP();
        actions.endProgram();
    }

    void Parser::programP() {
        if (!check(TokenType::Function) && !check(TokenType::CompilerEof)) {
            reportExpected("'function' or end of input");
            recoverFunction();
        }
        if (check(TokenType::Function)) {
            try {
                function();
            } catch (const SyntaxError &) {
                recoverFunction();
            }
            programP();
        }
    }

    void Parser::params(std::vector<Type> &types) {
        if (startsType(peek().type)) {
            paramList(types);
        }
    }

    // ParamList -> Type ID {@declareParameter} ParamListP
    void Parser::paramList(std::vector<Type> &types) {
        Type declared;
        type(declared);
        const Token &name = match(TokenType::Identifier);
        types.push_back(actions.declareParameter(declared, name));
        paramListP(types);
    }

    // ParamListP -> , Type ID {@declareParameter} ParamListP | empty
    void Parser::paramListP(std::vector<Type> &types) {
        if (check(TokenType::Comma)) {
            consume();
            Type declared;
            type(declared);
            const Token &name = match(TokenType::Identifier);
            types.push_back(actions.declareParameter(declared, name));
            paramListP(types);
        }
    }

    void Parser::type(Type &value) {
        switch (peek().type) {
        case TokenType::Scalar: value = actions.makeScalar(consume()); break;
        case TokenType::String:
            consume();
            value = actions.makeString();
            break;
        case TokenType::Vector: {
            consume();
            match(TokenType::Less);
            const Token &scalar = match(TokenType::Scalar);
            typeP(scalar, value);
            break;
        }
        case TokenType::Matrix: {
            consume();
            match(TokenType::Less);
            const Token &scalar = match(TokenType::Scalar);
            typeP2(scalar, value);
            break;
        }
        default: fail("a type");
        }
    }

    // TypeP -> > | , INT {@makeVector} >
    void Parser::typeP(const Token &scalar, Type &value) {
        switch (peek().type) {
        case TokenType::Greater:
            consume();
            value = actions.makeVector(scalar, nullptr);
            break;
        case TokenType::Comma: {
            consume();
            const Token &size = match(TokenType::Int);
            value = actions.makeVector(scalar, &size);
            match(TokenType::Greater);
            break;
        }
        default: fail("'>' or ','");
        }
    }

    // TypeP2 -> > | , INT , INT {@makeMatrix} >
    void Parser::typeP2(const Token &scalar, Type &value) {
        switch (peek().type) {
        case TokenType::Greater:
            consume();
            value = actions.makeMatrix(scalar, nullptr, nullptr);
            break;
        case TokenType::Comma: {
            consume();
            const Token &rows = match(TokenType::Int);
            match(TokenType::Comma);
            const Token &cols = match(TokenType::Int);
            value = actions.makeMatrix(scalar, &rows, &cols);
            match(TokenType::Greater);
            break;
        }
        default: fail("'>' or ','");
        }
    }

    // Stmts -> {StmtsP.in = Next} StmtsP
    void Parser::stmts(Outcomes &out) {
        stmtsP(semantic::Next, false, out);
    }

    // StmtsP -> {@unreachable} Stmt {StmtsP1.in = sequence(StmtsP.in, Stmt.out)} StmtsP1 | empty
    // `warned` gives one warning for a whole stretch of unreachable statements.
    void Parser::stmtsP(Outcomes in, bool warned, Outcomes &out) {
        if (startsStatement(peek().type)) {
            const std::size_t base = braceDepth;
            if ((in & semantic::Next) == 0 && !warned) {
                actions.unreachable(peek());
                warned = true;
            }
            Outcomes result = in;
            try {
                Outcomes statement = 0;
                stmt(statement);
                result = semantic::sequence(in, statement);
            } catch (const SyntaxError &) {
                recoverStatement(base);
            }
            stmtsP(result, warned, out);
        } else if (!endsStatements(peek().type)) {
            reportExpected("a statement or '}'");
            recoverStatement(braceDepth);
            stmtsP(in, warned, out);
        } else {
            out = in;
        }
    }

    void Parser::stmt(Outcomes &out) {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        switch (peek().type) {
        case TokenType::Scalar:
        case TokenType::String:
        case TokenType::Vector:
        case TokenType::Matrix: {
            // Type ID = Expr {@initialize} ;
            Type declared;
            type(declared);
            const Token &name = match(TokenType::Identifier);
            const Token &op = match(TokenType::Assignment);
            Value value;
            expr(value);
            actions.initialize(declared, name, op, value);
            match(TokenType::Semicolon);
            out = semantic::Next;
            break;
        }
        case TokenType::Identifier: {
            const Token &name = consume();
            stmtP(name);
            out = semantic::Next;
            break;
        }
        case TokenType::If: {  // IF {@beginIf} ( Expr {@ifCondition} ) Block {@endBranch} ElseIfs
                               // StmtP2 {@endIf}
            const Token &keyword = consume();
            actions.beginIf();
            match(TokenType::LParen);
            Value condition;
            expr(condition);
            actions.ifCondition(condition, keyword);
            match(TokenType::RParen);
            Outcomes branch = 0;
            bracedStmts(branch, true);
            actions.endBranch();
            Outcomes elseIfBranches = 0;
            elseIfs(elseIfBranches);
            Outcomes elseBranch = 0;
            stmtP2(elseBranch);
            actions.endIf();
            out = branch | elseIfBranches | elseBranch;
            break;
        }
        case TokenType::For:
            consume();
            match(TokenType::LParen);
            {
                Type declared;
                type(declared);
                const Token &name = match(TokenType::Identifier);
                stmtP3(declared, name, out);
            }
            break;
        case TokenType::Until: {  // UNTIL {@enterLoop @beginUntil} ( Expr {@untilCondition} ) Block
                                  // {@endLoop}
            const Token &keyword = consume();
            const LoopGuard loop(actions);
            actions.beginUntil();
            match(TokenType::LParen);
            Value condition;
            expr(condition);
            actions.untilCondition(condition, keyword);
            match(TokenType::RParen);
            Outcomes body = 0;
            bracedStmts(body, true);
            actions.endLoop();
            out = semantic::testedFirst(body);
            break;
        }
        case TokenType::Do: {  // DO {@enterLoop @beginDo} Block {@endDoBody} UNTIL ( Expr
                               // {@doCondition} ) ;
            consume();
            const LoopGuard loop(actions);
            actions.beginDo();
            Outcomes body = 0;
            bracedStmts(body, true);
            actions.endDoBody();
            const Token &until = match(TokenType::Until);
            match(TokenType::LParen);
            Value condition;
            expr(condition);
            actions.doCondition(condition, until);
            match(TokenType::RParen);
            match(TokenType::Semicolon);
            out = semantic::testedLast(body);
            break;
        }
        case TokenType::CaseOf: {  // CASEOF ( Expr {@caseSubject} ) { {@enterCaseof} Cases StmtP4
            const Token &keyword = consume();
            match(TokenType::LParen);
            Value subject;
            expr(subject);
            subject = actions.caseSubject(subject, keyword);
            match(TokenType::RParen);
            match(TokenType::LBrace);
            const CaseofGuard caseof(actions, subject);
            Outcomes arms = 0;
            cases(arms);
            Outcomes last = 0;
            stmtP4(last);
            out = arms | last;
            break;
        }
        case TokenType::Return: {  // RETURN Expr {@returnStatement} ;
            const Token &keyword = consume();
            Value value;
            expr(value);
            actions.returnStatement(value, keyword);
            match(TokenType::Semicolon);
            out = semantic::Returns;
            break;
        }
        case TokenType::Break: {  // BREAK ;
            const Token &keyword = consume();
            match(TokenType::Semicolon);
            out = actions.breakStatement(keyword);
            break;
        }
        case TokenType::Continue: {  // CONTINUE ;
            const Token &keyword = consume();
            match(TokenType::Semicolon);
            out = actions.continueStatement(keyword);
            break;
        }
        default: fail("a statement");
        }
    }

    // StmtP -> = Expr {@assign} ; | [ Expr ] {@subscript} StmtP5 | ( Args ) {@call} ;
    void Parser::stmtP(const Token &name) {
        switch (peek().type) {
        case TokenType::Assignment: {
            const Value target = actions.use(name);
            const Token &op = consume();
            Value value;
            expr(value);
            actions.assign(target, name, op, value);
            match(TokenType::Semicolon);
            break;
        }
        case TokenType::LBracket: {
            const Value target = actions.use(name);
            const Token &bracket = consume();
            Value index;
            expr(index);
            const Value row = actions.subscript(target, index, bracket);
            match(TokenType::RBracket);
            stmtP5(name, row);
            break;
        }
        case TokenType::LParen: {
            consume();
            std::vector<Value> arguments;
            args(arguments);
            match(TokenType::RParen);
            actions.call(name, arguments);
            match(TokenType::Semicolon);
            break;
        }
        default: fail("'(', '[' or an assignment operator");
        }
    }

    void Parser::stmtP2(Outcomes &out) {
        if (check(TokenType::Else)) {
            consume();
            bracedStmts(out, true);
        } else {
            out = semantic::Next;  // no else: the condition can be false
        }
    }

    // StmtP3 -> = Expr ... Expr ) {@forBounds} Body | IN Expr ) {@forElements} Body
    // The loop variable and the body share one scope.
    void Parser::stmtP3(const Type &declared, const Token &name, Outcomes &out) {
        const ScopeGuard scope(actions);
        const LoopGuard loop(actions);
        Type loopType = declared;
        switch (peek().type) {
        case TokenType::Assignment: {
            const Token &op = consume();
            Value first;
            expr(first);
            const Token &ellipsis = match(TokenType::Ellipsis);
            Value last;
            expr(last);
            loopType = actions.forBounds(declared, name, op, first, ellipsis, last);
            match(TokenType::RParen);
            break;
        }
        case TokenType::In: {
            const Token &in = consume();
            Value collection;
            expr(collection);
            loopType = actions.forElements(declared, name, in, collection);
            match(TokenType::RParen);
            break;
        }
        default: fail("an assignment operator or 'in'");
        }
        actions.declareLoopVariable(loopType, name);
        Outcomes body = 0;
        bracedStmts(body, false);
        actions.endLoop();
        out = semantic::testedFirst(body);
    }

    // StmtP4 -> } | DEFAULT : {@enterScope} Stmts {@exitScope} }
    void Parser::stmtP4(Outcomes &out) {
        switch (peek().type) {
        case TokenType::RBrace:
            consume();
            out = semantic::Next;  // no default: no arm may match
            break;
        case TokenType::Default: {
            consume();
            match(TokenType::Colon);
            Outcomes arm = 0;
            {
                const ScopeGuard scope(actions);
                stmts(arm);
            }
            match(TokenType::RBrace);
            out = semantic::leaveArm(arm);
            break;
        }
        default: fail("'default' or '}'");
        }
    }

    // StmtP5 -> = Expr {@assign} ; | [ Expr ] {@subscript} = Expr {@assign} ;
    void Parser::stmtP5(const Token &name, const Value &row) {
        switch (peek().type) {
        case TokenType::Assignment: {
            const Token &op = consume();
            Value value;
            expr(value);
            actions.assign(row, name, op, value);
            match(TokenType::Semicolon);
            break;
        }
        case TokenType::LBracket: {
            const Token &bracket = consume();
            Value index;
            expr(index);
            const Value cell = actions.subscript(row, index, bracket);
            match(TokenType::RBracket);
            const Token &op = match(TokenType::Assignment);
            Value value;
            expr(value);
            actions.assign(cell, name, op, value);
            match(TokenType::Semicolon);
            break;
        }
        default: fail("an assignment operator or '['");
        }
    }

    void Parser::elseIfs(Outcomes &out) {
        elseIfsP(out);
    }

    // ElseIfsP -> ELSEIF ( Expr {@ifCondition} ) Block {@endBranch} ElseIfsP | empty
    void Parser::elseIfsP(Outcomes &out) {
        if (check(TokenType::ElseIf)) {
            const Token &keyword = consume();
            match(TokenType::LParen);
            Value condition;
            expr(condition);
            actions.ifCondition(condition, keyword);
            match(TokenType::RParen);
            Outcomes branch = 0;
            bracedStmts(branch, true);
            actions.endBranch();
            Outcomes rest = 0;
            elseIfsP(rest);
            out = branch | rest;
        } else {
            out = 0;
        }
    }

    void Parser::cases(Outcomes &out) {
        casesP(out);
    }

    // CasesP -> CASE CaseVal {@caseLabel} : {@enterScope} Stmts {@exitScope} CasesP | empty
    void Parser::casesP(Outcomes &out) {
        if (check(TokenType::Case)) {
            consume();
            caseVal();
            match(TokenType::Colon);
            Outcomes arm = 0;
            {
                const ScopeGuard scope(actions);
                stmts(arm);
            }
            actions.endCase();
            Outcomes rest = 0;
            casesP(rest);
            out = semantic::leaveArm(arm) | rest;
        } else {
            out = 0;
        }
    }

    void Parser::caseVal() {
        switch (peek().type) {
        case TokenType::Int:
        case TokenType::Float:
        case TokenType::StringLit:
        case TokenType::BoolLit:   actions.caseLabel(consume(), nullptr); break;
        case TokenType::PlusMinus: {
            const Token &sign = consume();
            const Token *number = nullptr;
            caseValP(number);
            actions.caseLabel(sign, number);
            break;
        }
        default: fail("a case value");
        }
    }

    void Parser::caseValP(const Token *&number) {
        if (check(TokenType::Int) || check(TokenType::Float)) {
            number = &consume();
        } else {
            fail("an integer or float literal");
        }
    }

    // Expr -> AndExpr {ExprP.in = AndExpr.value} ExprP
    void Parser::expr(Value &value) {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        Value left;
        andExpr(left);
        exprP(left, value);
    }

    // ExprP -> OR {@beginLogical} AndExpr {ExprP1.in = @logical(ExprP.in, AndExpr.value)} ExprP1
    //        | empty
    void Parser::exprP(const Value &in, Value &out) {
        if (check(TokenType::Or)) {
            const Token &op = consume();
            actions.beginLogical(in, op);
            Value right;
            andExpr(right);
            const Value combined = actions.logical(in, right, op);
            exprP(combined, out);
        } else {
            out = in;
        }
    }

    void Parser::andExpr(Value &value) {
        Value left;
        notExpr(left);
        andExprP(left, value);
    }

    // AndExprP -> AND {@beginLogical} NotExpr {AndExprP1.in = @logical(...)} AndExprP1 | empty
    void Parser::andExprP(const Value &in, Value &out) {
        if (check(TokenType::And)) {
            const Token &op = consume();
            actions.beginLogical(in, op);
            Value right;
            notExpr(right);
            const Value combined = actions.logical(in, right, op);
            andExprP(combined, out);
        } else {
            out = in;
        }
    }

    // NotExpr -> NOT NotExpr1 {@logicalNot} | Comp
    void Parser::notExpr(Value &value) {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        if (check(TokenType::Not)) {
            const Token &op = consume();
            Value operand;
            notExpr(operand);
            value = actions.logicalNot(operand, op);
        } else {
            comp(value);
        }
    }

    void Parser::comp(Value &value) {
        Value left;
        sum(left);
        compP(left, value);
    }

    // CompP -> < Sum {@comparison} | > Sum | <= Sum | >= Sum | IS CompP2 | empty
    void Parser::compP(const Value &in, Value &out) {
        switch (peek().type) {
        case TokenType::Less:
        case TokenType::Greater:
        case TokenType::LessEq:
        case TokenType::GreaterEq: {
            const Token &op = consume();
            Value right;
            sum(right);
            out = actions.comparison(in, right, op, false);
            break;
        }
        case TokenType::Is: {
            const Token &op = consume();
            compP2(in, op, out);
            break;
        }
        default: out = in; break;
        }
    }

    // CompP2 -> Sum {@comparison} | NOT Sum {@comparison}
    void Parser::compP2(const Value &in, const Token &op, Value &out) {
        const bool negated = check(TokenType::Not);
        if (negated) {
            consume();
        }
        Value right;
        sum(right);
        out = actions.comparison(in, right, op, negated);
    }

    void Parser::sum(Value &value) {
        Value left;
        product(left);
        sumP(left, value);
    }

    // SumP -> PLUSMINUS Product {SumP1.in = @arithmetic(SumP.in, Product.value)} SumP1 | empty
    void Parser::sumP(const Value &in, Value &out) {
        if (check(TokenType::PlusMinus)) {
            const Token &op = consume();
            Value right;
            product(right);
            const Value combined = actions.arithmetic(in, right, op);
            sumP(combined, out);
        } else {
            out = in;
        }
    }

    void Parser::product(Value &value) {
        Value left;
        operand(left);
        productP(left, value);
    }

    // ProductP -> STAR_SLASH_MOD Operand {ProductP1.in = @arithmetic(...)} ProductP1
    //           | .* Operand ... | ./ Operand ... | empty
    void Parser::productP(const Value &in, Value &out) {
        switch (peek().type) {
        case TokenType::StarSlashMod:
        case TokenType::DotStar:
        case TokenType::DotSlash:     {
            const Token &op = consume();
            Value right;
            operand(right);
            const Value combined = actions.arithmetic(in, right, op);
            productP(combined, out);
            break;
        }
        default: out = in; break;
        }
    }

    // Operand -> PLUSMINUS Operand1 {@sign} | IndexedData
    void Parser::operand(Value &value) {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        if (check(TokenType::PlusMinus)) {
            const Token &op = consume();
            Value inner;
            operand(inner);
            value = actions.sign(inner, op);
        } else {
            indexedData(value);
        }
    }

    void Parser::indexedData(Value &value) {
        Value left;
        data(left);
        indexedDataP(left, value);
    }

    // IndexedDataP -> ' {@transpose} IndexedDataP1 | [ Expr ] {@subscript} IndexedDataP1 | empty
    void Parser::indexedDataP(const Value &in, Value &out) {
        switch (peek().type) {
        case TokenType::Transpose: {
            const Token &op = consume();
            const Value transposed = actions.transpose(in, op);
            indexedDataP(transposed, out);
            break;
        }
        case TokenType::LBracket: {
            const Token &bracket = consume();
            Value index;
            expr(index);
            const Value element = actions.subscript(in, index, bracket);
            match(TokenType::RBracket);
            indexedDataP(element, out);
            break;
        }
        default: out = in; break;
        }
    }

    // Data -> ID {DataP.name = ID} DataP | INT | FLOAT | STRING_LIT | BOOL_LIT | ( Expr ) {@group}
    //       | [ Args ] {@arrayLiteral}
    void Parser::data(Value &value) {
        switch (peek().type) {
        case TokenType::Identifier: {
            const Token &name = consume();
            dataP(name, value);
            break;
        }
        case TokenType::Int:
        case TokenType::Float:
        case TokenType::StringLit:
        case TokenType::BoolLit:   value = actions.literal(consume()); break;
        case TokenType::LParen:
            consume();
            expr(value);
            match(TokenType::RParen);
            value = actions.group(value);
            break;
        case TokenType::LBracket: {
            const Token &bracket = consume();
            std::vector<Value> elements;
            args(elements);
            match(TokenType::RBracket);
            value = actions.arrayLiteral(bracket, elements);
            break;
        }
        default: fail("an expression");
        }
    }

    // DataP -> ( Args ) {@call} | empty {@use}
    void Parser::dataP(const Token &name, Value &out) {
        if (check(TokenType::LParen)) {
            consume();
            std::vector<Value> arguments;
            args(arguments);
            match(TokenType::RParen);
            out = actions.call(name, arguments);
        } else {
            out = actions.use(name);
        }
    }

    void Parser::args(std::vector<Value> &values) {
        if (startsExpression(peek().type)) {
            argList(values);
        }
    }

    void Parser::argList(std::vector<Value> &values) {
        Value first;
        expr(first);
        values.push_back(first);
        argListP(values);
    }

    void Parser::argListP(std::vector<Value> &values) {
        if (check(TokenType::Comma)) {
            consume();
            Value next;
            expr(next);
            values.push_back(next);
            argListP(values);
        }
    }

}  // namespace octac::parser
