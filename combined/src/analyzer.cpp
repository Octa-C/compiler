#include "analyzer.hpp"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace octac::combined {

    using lexer::Token;
    using lexer::TokenType;
    using utils::Severity;
    using namespace semantic;

    namespace {

        /// The most statements and expressions that may be open at once.
        constexpr std::size_t kMaxNesting = 1000;

        /// A 128-bit integer, wide enough to hold any sum, difference or product of two i64.
        __extension__ typedef __int128 Wide;
        /// The unsigned 128-bit integer, to print a Wide.
        __extension__ typedef unsigned __int128 UnsignedWide;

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
         * @brief @enterScope when it is made and @exitScope when it goes away, so a scope is
         *        closed even when a syntax error leaves the production early.
         */
        class ScopeGuard {
        public:
            explicit ScopeGuard(SymbolTable &table) : symbols(table) {
                symbols.enterScope();
            }
            ~ScopeGuard() {
                symbols.exitScope();
            }
            ScopeGuard(const ScopeGuard &) = delete;
            ScopeGuard &operator=(const ScopeGuard &) = delete;

        private:
            SymbolTable &symbols;
        };

        /**
         * @brief Counts one more enclosing loop or caseof while it is in scope.
         */
        class CountGuard {
        public:
            explicit CountGuard(int &count) : counter(count) {
                ++counter;
            }
            ~CountGuard() {
                --counter;
            }
            CountGuard(const CountGuard &) = delete;
            CountGuard &operator=(const CountGuard &) = delete;

        private:
            int &counter;
        };

        /**
         * @brief Tells whether a token type can begin a Type.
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
         */
        std::string describeFound(const Token &token) {
            if (token.type == TokenType::CompilerEof) {
                return "end of input";
            }
            return "'" + token.value + "'";
        }

        /**
         * @brief Gives a variable the sizes of the value it was initialized with.
         */
        Type withSizes(const Type &declared, const Type &value) {
            if (isArray(declared) && sameShape(declared, value)) {
                return merge(declared, value);
            }
            return declared;
        }

        /**
         * @brief Spells a token as it is written in the source; its length is the underline.
         */
        std::string spelling(const Token &token) {
            switch (token.type) {
            case TokenType::Function:  return "function";
            case TokenType::Return:    return "return";
            case TokenType::If:        return "if";
            case TokenType::ElseIf:    return "elseif";
            case TokenType::Else:      return "else";
            case TokenType::For:       return "for";
            case TokenType::Do:        return "do";
            case TokenType::Until:     return "until";
            case TokenType::CaseOf:    return "caseof";
            case TokenType::Case:      return "case";
            case TokenType::Default:   return "default";
            case TokenType::Break:     return "break";
            case TokenType::Continue:  return "continue";
            case TokenType::In:        return "in";
            case TokenType::Or:        return "or";
            case TokenType::And:       return "and";
            case TokenType::Not:       return "not";
            case TokenType::Is:        return "is";
            case TokenType::Vector:    return "vector";
            case TokenType::Matrix:    return "matrix";
            case TokenType::String:    return "string";
            case TokenType::LBrace:    return "{";
            case TokenType::RBrace:    return "}";
            case TokenType::LParen:    return "(";
            case TokenType::RParen:    return ")";
            case TokenType::LBracket:  return "[";
            case TokenType::RBracket:  return "]";
            case TokenType::Semicolon: return ";";
            case TokenType::Comma:     return ",";
            case TokenType::Colon:     return ":";
            case TokenType::Arrow:     return "->";
            case TokenType::Ellipsis:  return "...";
            case TokenType::Transpose: return "'";
            case TokenType::Less:      return "<";
            case TokenType::Greater:   return ">";
            case TokenType::LessEq:    return "<=";
            case TokenType::GreaterEq: return ">=";
            case TokenType::DotStar:   return ".*";
            case TokenType::DotSlash:  return "./";
            default:                   return token.value;  // identifiers, literals, SCALAR and the other operators
            }
        }

        /**
         * @brief Tells whether a case label can be compared with the value of a caseof.
         */
        bool comparable(const Type &subject, const Type &label) {
            if (subject.kind == TypeKind::String || label.kind == TypeKind::String) {
                return subject.kind == label.kind;
            }
            return isBool(subject) == isBool(label);
        }

        /**
         * @brief Writes a 128-bit integer in decimal.
         */
        std::string wideText(Wide value) {
            UnsignedWide magnitude = value < 0 ? UnsignedWide{0} - static_cast<UnsignedWide>(value)
                                               : static_cast<UnsignedWide>(value);
            std::string text;
            do {
                text.push_back(static_cast<char>('0' + static_cast<int>(magnitude % 10)));
                magnitude /= 10;
            } while (magnitude != 0);
            if (value < 0) {
                text.push_back('-');
            }
            std::reverse(text.begin(), text.end());
            return text;
        }

        /**
         * @brief Tells whether an integer computed in 128 bits fits a scalar type.
         */
        bool fitsWide(Wide value, Scalar scalar) {
            if (value < LLONG_MIN || value > LLONG_MAX) {
                return false;
            }
            return fits(Constant{false, static_cast<long long>(value), 0.0}, scalar);
        }

        /**
         * @brief Writes the message for a constant result that does not fit its type.
         */
        std::string overflow(const std::string &value, Scalar scalar) {
            return "overflow in constant expression: " + value + " does not fit in '" +
                   scalarName(scalar) + "'";
        }

        /**
         * @brief Gives the value of a constant as a double.
         */
        double real(const Constant &value) {
            return value.real ? value.number : static_cast<double>(value.integer);
        }

        /**
         * @brief Tells whether a constant is zero.
         */
        bool isZero(const Constant &value) {
            return value.real ? value.number == 0.0 : value.integer == 0;
        }

        /**
         * @brief testedFirst: the outcomes of a `until` or `for` loop, whose body may not run.
         */
        Outcomes testedFirst(Outcomes body) {
            return Next | (body & Returns);
        }

        /**
         * @brief testedLast: the outcomes of a `do ... until` loop, whose body runs once.
         */
        Outcomes testedLast(Outcomes body) {
            const bool ends = (body & (Next | Breaks | Continues)) != 0;
            return (body & Returns) | (ends ? Next : 0U);
        }

        /**
         * @brief leaveArm: the outcomes of a caseof arm, where a break leaves the caseof.
         */
        Outcomes leaveArm(Outcomes arm) {
            const bool breaks = (arm & Breaks) != 0;
            return (arm & ~Breaks) | (breaks ? Next : 0U);
        }

    }  // namespace

    Analyzer::Analyzer(const std::vector<Token> &tokenStream,
                       utils::DiagnosticReporter &diagnostics)
        : tokens(tokenStream), reporter(diagnostics) {
    }

    // ---------------------------------------------------------------- tokens and syntax errors

    const Token &Analyzer::peek() const {
        return tokens[std::min(pos, tokens.size() - 1)];
    }

    bool Analyzer::check(TokenType type) const {
        return peek().type == type;
    }

    const Token &Analyzer::take() {
        const Token &token = peek();
        skip();
        return token;
    }

    const Token &Analyzer::expect(TokenType type) {
        if (!check(type)) {
            fail(lexer::tokenTypeDescription(type));
        }
        return take();
    }

    void Analyzer::reportExpected(const std::string &what) {
        ++errors;
        if (lastErrorPos == pos) {
            return;
        }
        lastErrorPos = pos;
        const Token &found = peek();
        reporter.error(found.line, found.column, std::max<std::size_t>(found.value.size(), 1),
                       "expected " + what + " but found " + describeFound(found));
    }

    void Analyzer::fail(const std::string &what) {
        reportExpected(what);
        throw SyntaxError{};
    }

    void Analyzer::tooDeep() {
        ++errors;
        const Token &found = peek();
        reporter.error(found.line, found.column, std::max<std::size_t>(found.value.size(), 1),
                       "nesting is too deep (more than " + std::to_string(kMaxNesting) +
                           " levels)");
        throw SyntaxError{};
    }

    void Analyzer::skip() {
        if (check(TokenType::LBrace)) {
            ++braceDepth;
        } else if (check(TokenType::RBrace) && braceDepth > 0) {
            --braceDepth;
        }
        if (pos < tokens.size() - 1) {
            ++pos;
        }
    }

    void Analyzer::recoverStatement(std::size_t base) {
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

    void Analyzer::recoverFunction() {
        while (!check(TokenType::Function) && !check(TokenType::CompilerEof)) {
            skip();
        }
        braceDepth = 0;
    }

    // ---------------------------------------------------------------- semantic diagnostics

    void Analyzer::diagnose(Severity severity, std::size_t line, std::size_t column,
                            std::size_t length, const std::string &message) {
        pending.push_back(Pending{severity, line, column, length, message});
    }

    void Analyzer::error(const Token &at, const std::string &message) {
        diagnose(Severity::Error, at.line, at.column, spelling(at).size(), message);
    }

    void Analyzer::warning(const Token &at, const std::string &message) {
        diagnose(Severity::Warning, at.line, at.column, spelling(at).size(), message);
    }

    bool Analyzer::analyze() {
        program();
        if (errors > 0) {
            return false;  // the semantic diagnostics are dropped: syntax errors come first
        }
        for (const Pending &item : pending) {
            reporter.report(item.severity, item.line, item.column, item.length, item.message);
        }
        return true;
    }

    // ---------------------------------------------------------------- program and functions

    // Program -> FUNCTION ID ( Params ) -> Type { Stmts } ProgramP { @checkMain }
    void Analyzer::program() {
        try {
            function();
        } catch (const SyntaxError &) {
            recoverFunction();
        }
        programP();
        checkMain();
    }

    // ProgramP -> FUNCTION ID ( Params ) -> Type { Stmts } ProgramP | ε
    void Analyzer::programP() {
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

    // FUNCTION ID ( {@enterScope} Params ) -> Type {current = ID; returnType = Type.type}
    //   {@define} '{' Stmts '}' {@exitScope} {@missingReturn}
    void Analyzer::function() {
        expect(TokenType::Function);
        const Token &name = expect(TokenType::Identifier);
        expect(TokenType::LParen);
        Outcomes body = 0;
        {
            const ScopeGuard scope(symbols);  // @enterScope
            const std::vector<Type> types = params();
            expect(TokenType::RParen);
            expect(TokenType::Arrow);
            const Type result = type();
            current = name.value;
            returnType = result;
            // defined before the body is read, so that the function can call itself
            define(name, Function{types, result, name.line, name.column});
            expect(TokenType::LBrace);
            body = stmts();
            end = expect(TokenType::RBrace);
        }  // @exitScope
        // @missingReturn; main is allowed to end without a return: it then returns 0
        if ((body & Next) != 0 && name.value != "main") {
            warning(end, "control reaches the end of function '" + name.value +
                             "' without returning a value; it returns the zero value of '" +
                             typeName(returnType) + "'");
        }
    }

    // Params -> ParamList | ε
    std::vector<Type> Analyzer::params() {
        if (startsType(peek().type)) {
            return paramList();
        }
        return {};
    }

    // ParamList -> Type ID {@declare(Type.type, ID, Parameter)} ParamListP
    std::vector<Type> Analyzer::paramList() {
        std::vector<Type> types;
        types.push_back(type());
        declare(types.back(), expect(TokenType::Identifier), SymbolKind::Parameter);
        paramListP(types);
        return types;
    }

    // ParamListP -> , Type ID {@declare(Type.type, ID, Parameter)} ParamListP | ε
    void Analyzer::paramListP(std::vector<Type> &types) {
        if (check(TokenType::Comma)) {
            take();
            types.push_back(type());
            declare(types.back(), expect(TokenType::Identifier), SymbolKind::Parameter);
            paramListP(types);
        }
    }

    // ---------------------------------------------------------------- types

    // Type -> SCALAR | STRING | VECTOR < SCALAR TypeP | MATRIX < SCALAR TypeP2
    Type Analyzer::type() {
        switch (peek().type) {
        case TokenType::Scalar: return scalarType(scalarFromName(take().value));
        case TokenType::String: {
            take();
            Type result;
            result.kind = TypeKind::String;
            return result;
        }
        case TokenType::Vector: {
            take();
            expect(TokenType::Less);
            return typeP(scalarFromName(expect(TokenType::Scalar).value));  // TypeP.scalar
        }
        case TokenType::Matrix: {
            take();
            expect(TokenType::Less);
            return typeP2(scalarFromName(expect(TokenType::Scalar).value));  // TypeP2.scalar
        }
        default: fail("a type");
        }
    }

    // TypeP -> > | , INT {cols = @dimension(INT)} >
    Type Analyzer::typeP(Scalar scalar) {
        Type result;
        result.scalar = scalar;
        result.kind = TypeKind::Vector;
        switch (peek().type) {
        case TokenType::Greater: take(); return result;
        case TokenType::Comma:   {
            take();
            const std::optional<std::size_t> cols = dimension(expect(TokenType::Int));
            expect(TokenType::Greater);
            if (!cols) {
                return Type{};  // a bad size makes the whole type an error
            }
            result.cols = *cols;
            return result;
        }
        default: fail("'>' or ','");
        }
    }

    // TypeP2 -> > | , INT1 {rows = @dimension(INT1)} , INT2 {cols = @dimension(INT2)} >
    Type Analyzer::typeP2(Scalar scalar) {
        Type result;
        result.scalar = scalar;
        result.kind = TypeKind::Matrix;
        switch (peek().type) {
        case TokenType::Greater: take(); return result;
        case TokenType::Comma:   {
            take();
            // both sizes are read, so that each bad one is reported
            const std::optional<std::size_t> rows = dimension(expect(TokenType::Int));
            expect(TokenType::Comma);
            const std::optional<std::size_t> cols = dimension(expect(TokenType::Int));
            expect(TokenType::Greater);
            if (!rows || !cols) {
                return Type{};
            }
            result.rows = *rows;
            result.cols = *cols;
            return result;
        }
        default: fail("'>' or ','");
        }
    }

    // ---------------------------------------------------------------- statements

    // '{' {@enterScope} Stmts {@exitScope} '}'
    Outcomes Analyzer::block() {
        expect(TokenType::LBrace);
        const Outcomes result = scopedStmts();
        expect(TokenType::RBrace);
        return result;
    }

    // '{' Stmts '}' without a scope of its own: the body of a for
    Outcomes Analyzer::bracedStmts() {
        expect(TokenType::LBrace);
        const Outcomes result = stmts();
        expect(TokenType::RBrace);
        return result;
    }

    // {@enterScope} Stmts {@exitScope}: a caseof arm
    Outcomes Analyzer::scopedStmts() {
        const ScopeGuard scope(symbols);
        return stmts();
    }

    // Stmts -> {StmtsP.in = Next} StmtsP
    Outcomes Analyzer::stmts() {
        return stmtsP(Next, false);
    }

    // StmtsP -> {@unreachable} Stmt {StmtsP1.in = seq(StmtsP.in, Stmt.out)} StmtsP1 | ε
    // `warned` gives one warning for a whole dead stretch.
    Outcomes Analyzer::stmtsP(Outcomes in, bool warned) {
        if (startsStatement(peek().type)) {
            const std::size_t base = braceDepth;
            if ((in & Next) == 0 && !warned) {
                warning(peek(), "unreachable code");  // @unreachable
                warned = true;
            }
            Outcomes result = in;
            try {
                const Outcomes out = stmt();
                if ((in & Next) != 0) {
                    result = (in & ~Next) | out;  // seq(in, out)
                }
            } catch (const SyntaxError &) {
                recoverStatement(base);
            }
            return stmtsP(result, warned);
        }
        if (!endsStatements(peek().type)) {
            reportExpected("a statement or '}'");
            recoverStatement(braceDepth);
            return stmtsP(in, warned);
        }
        return in;
    }

    Outcomes Analyzer::stmt() {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        switch (peek().type) {
        case TokenType::Scalar:
        case TokenType::String:
        case TokenType::Vector:
        case TokenType::Matrix: {
            // Type ID = Expr {@convert} {@declare} ;  The initializer is checked before the name
            // is declared, so it cannot see the name.
            const Type declared = type();
            const Token &name = expect(TokenType::Identifier);
            const Token &op = expect(TokenType::Assignment);
            const Type value = expr();
            if (op.value != "=") {
                error(op, "'" + op.value + "' cannot be used in a declaration");
            } else {
                convert(value, declared, name, " in initialization of '" + name.value + "'");
            }
            declare(withSizes(declared, value), name, SymbolKind::Variable);
            expect(TokenType::Semicolon);
            return Next;
        }
        case TokenType::Identifier:  // ID {StmtP.name = ID} StmtP
            stmtP(take());
            return Next;
        case TokenType::If: {  // IF ( Expr {@condition} ) Block ElseIfs StmtP2
            const Token &keyword = take();
            expect(TokenType::LParen);
            condition(expr(), keyword);
            expect(TokenType::RParen);
            Outcomes result = block();
            result |= elseIfsP();
            result |= stmtP2();
            return result;
        }
        case TokenType::For: {  // FOR ( Type ID {StmtP3.declared, StmtP3.name} StmtP3
            take();
            expect(TokenType::LParen);
            const Type declared = type();
            return stmtP3(declared, expect(TokenType::Identifier));
        }
        case TokenType::Until: {  // UNTIL ( Expr {@condition} ) {++loops} Block {--loops}
            const Token &keyword = take();
            expect(TokenType::LParen);
            condition(expr(), keyword);
            expect(TokenType::RParen);
            const CountGuard loop(loops);
            return testedFirst(block());
        }
        case TokenType::Do: {  // DO {++loops} Block {--loops} UNTIL ( Expr {@condition} ) ;
            take();
            Outcomes body = 0;
            {
                const CountGuard loop(loops);
                body = block();
            }
            const Token &until = expect(TokenType::Until);
            expect(TokenType::LParen);
            condition(expr(), until);
            expect(TokenType::RParen);
            expect(TokenType::Semicolon);
            return testedLast(body);
        }
        case TokenType::CaseOf: {  // CASEOF ( Expr ) { {++caseofs} Cases StmtP4 {--caseofs}
            const Token &keyword = take();
            expect(TokenType::LParen);
            Type subject = expr();
            if (!isError(subject) && subject.kind != TypeKind::Scalar &&
                subject.kind != TypeKind::String) {
                error(keyword,
                      "caseof value must be a scalar or a string, got '" + typeName(subject) + "'");
                subject = Type{};  // the labels cannot be checked against it
            }
            expect(TokenType::RParen);
            expect(TokenType::LBrace);
            const CountGuard caseof(caseofs);
            Labels labels;
            Outcomes result = casesP(subject, labels);  // Cases.subject
            result |= stmtP4();
            return result;
        }
        case TokenType::Return: {  // RETURN Expr {@convert(Expr.type, returnType)} ;
            const Token &keyword = take();
            convert(expr(), returnType, keyword, " in return from '" + current + "'");
            expect(TokenType::Semicolon);
            return Returns;
        }
        case TokenType::Break: {  // BREAK ;
            const Token &keyword = take();
            expect(TokenType::Semicolon);
            if (loops == 0 && caseofs == 0) {
                error(keyword, "'break' is not inside a loop or caseof");
                return Next;
            }
            return Breaks;
        }
        case TokenType::Continue: {  // CONTINUE ;
            const Token &keyword = take();
            expect(TokenType::Semicolon);
            if (loops == 0) {
                error(keyword, "'continue' is not inside a loop");
                return Next;
            }
            return Continues;
        }
        default: fail("a statement");
        }
    }

    // StmtP -> = Expr {@assign} ; | [ Expr ] {@subscript} StmtP5 | ( Args ) {@call} ;
    void Analyzer::stmtP(const Token &name) {
        switch (peek().type) {
        case TokenType::LParen: {
            take();
            const std::vector<Type> arguments = args();
            expect(TokenType::RParen);
            call(name, arguments);
            expect(TokenType::Semicolon);
            return;
        }
        case TokenType::Assignment: {
            const Type target = use(name);
            const Token &op = take();
            assign(target, name, op, expr());
            expect(TokenType::Semicolon);
            return;
        }
        case TokenType::LBracket: {
            const Type target = use(name);
            const Token &bracket = take();
            const Type row = subscript(target, expr(), bracket);
            expect(TokenType::RBracket);
            stmtP5(name, row);  // StmtP5.row, StmtP5.name
            return;
        }
        default: fail("'(', '[' or an assignment operator");
        }
    }

    // StmtP2 -> ELSE Block | ε
    Outcomes Analyzer::stmtP2() {
        if (check(TokenType::Else)) {
            take();
            return block();
        }
        return Next;  // no else: the condition can be false
    }

    // StmtP3 -> = Expr ... Expr ) {@declare} '{' Stmts '}' | IN Expr ) {@declare} '{' Stmts '}'
    // The loop variable and the body share one scope.
    Outcomes Analyzer::stmtP3(const Type &declared, const Token &name) {
        const ScopeGuard scope(symbols);
        Type loopType = declared;
        switch (peek().type) {
        case TokenType::Assignment: {
            // FOR ( T i = a ... b ) counts from a to b, so i must be an integer
            const Token &op = take();
            const Type first = expr();
            const Token &ellipsis = expect(TokenType::Ellipsis);
            const Type last = expr();
            const bool plain = op.value == "=";
            if (!plain) {
                error(op, "'" + op.value + "' cannot be used in a declaration");
            }
            if (!isInteger(declared)) {
                error(name, "loop variable '" + name.value + "' must have an integer type, got '" +
                                typeName(declared) + "'");
            } else if (plain) {
                const std::string context = " in bound of '" + name.value + "'";
                convert(first, declared, op, context);
                convert(last, declared, ellipsis, context);
            }
            expect(TokenType::RParen);
            break;
        }
        case TokenType::In: {
            // FOR ( T x IN a ) takes each element of a vector, or each row of a matrix
            const Token &op = take();
            const Type first = expr();
            if (isArray(first)) {
                Type each = element(first);
                each.values = first.values;  // every element of a constant is checked
                convert(each, declared, name, " in loop variable '" + name.value + "'");
                loopType = withSizes(declared, each);
            } else if (!isError(first)) {
                error(op, "cannot loop over '" + typeName(first) + "'");
            }
            expect(TokenType::RParen);
            break;
        }
        default: fail("an assignment operator or 'in'");
        }
        declare(loopType, name, SymbolKind::Variable);
        const CountGuard loop(loops);
        return testedFirst(bracedStmts());
    }

    // StmtP4 -> } | DEFAULT : {@enterScope} Stmts {@exitScope} }
    Outcomes Analyzer::stmtP4() {
        switch (peek().type) {
        case TokenType::RBrace: take(); return Next;  // no default: no arm may match
        case TokenType::Default: {
            take();
            expect(TokenType::Colon);
            const Outcomes arm = leaveArm(scopedStmts());
            expect(TokenType::RBrace);
            return arm;
        }
        default: fail("'default' or '}'");
        }
    }

    // StmtP5 -> = Expr {@assign} ; | [ Expr ] {@subscript} = Expr {@assign} ;
    void Analyzer::stmtP5(const Token &name, const Type &row) {
        switch (peek().type) {
        case TokenType::Assignment: {
            const Token &op = take();
            assign(row, name, op, expr());
            expect(TokenType::Semicolon);
            return;
        }
        case TokenType::LBracket: {
            const Token &bracket = take();
            const Type cell = subscript(row, expr(), bracket);
            expect(TokenType::RBracket);
            const Token &op = expect(TokenType::Assignment);
            assign(cell, name, op, expr());
            expect(TokenType::Semicolon);
            return;
        }
        default: fail("an assignment operator or '['");
        }
    }

    // ElseIfsP -> ELSEIF ( Expr {@condition} ) Block ElseIfsP | ε
    Outcomes Analyzer::elseIfsP() {
        if (!check(TokenType::ElseIf)) {
            return 0;
        }
        const Token &keyword = take();
        expect(TokenType::LParen);
        condition(expr(), keyword);
        expect(TokenType::RParen);
        const Outcomes result = block();
        return result | elseIfsP();
    }

    // CasesP -> CASE CaseVal {@caseLabel} : {@enterScope} Stmts {@exitScope} CasesP | ε
    // Inherited: subject, the type of the caseof value, and labels, the labels before it.
    Outcomes Analyzer::casesP(const Type &subject, Labels &labels) {
        if (!check(TokenType::Case)) {
            return 0;
        }
        take();
        const CaseLabel label = caseVal();
        caseLabel(subject, label, labels);
        expect(TokenType::Colon);
        const Outcomes arm = leaveArm(scopedStmts());
        return arm | casesP(subject, labels);
    }

    // CaseVal -> INT | FLOAT | STRING_LIT | BOOL_LIT | PLUSMINUS CaseValP
    Analyzer::CaseLabel Analyzer::caseVal() {
        switch (peek().type) {
        case TokenType::Int:
        case TokenType::Float:
        case TokenType::StringLit:
        case TokenType::BoolLit:   {
            const Token &label = take();
            return CaseLabel{&label, label.value, literal(label), false};
        }
        case TokenType::PlusMinus: {
            const Token &sign = take();
            const Token &number = caseValP();
            return CaseLabel{&sign, sign.value + number.value, literal(number),
                             sign.value == "-"};
        }
        default: fail("a case value");
        }
    }

    // CaseValP -> INT | FLOAT
    const Token &Analyzer::caseValP() {
        if (check(TokenType::Int) || check(TokenType::Float)) {
            return take();
        }
        fail("an integer or float literal");
    }

    // ---------------------------------------------------------------- expressions

    // Expr -> AndExpr {ExprP.in = AndExpr.type} ExprP
    Type Analyzer::expr() {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        const Type left = andExpr();
        return exprP(left);
    }

    // ExprP -> OR AndExpr {ExprP1.in = @logical(ExprP.in, AndExpr.type)} ExprP1 | ε
    Type Analyzer::exprP(const Type &in) {
        if (!check(TokenType::Or)) {
            return in;
        }
        const Token &op = take();
        const Type right = andExpr();
        return exprP(logical(in, right, op));
    }

    // AndExpr -> NotExpr {AndExprP.in = NotExpr.type} AndExprP
    Type Analyzer::andExpr() {
        const Type left = notExpr();
        return andExprP(left);
    }

    // AndExprP -> AND NotExpr {AndExprP1.in = @logical(AndExprP.in, NotExpr.type)} AndExprP1 | ε
    Type Analyzer::andExprP(const Type &in) {
        if (!check(TokenType::And)) {
            return in;
        }
        const Token &op = take();
        const Type right = notExpr();
        return andExprP(logical(in, right, op));
    }

    // NotExpr -> NOT NotExpr1 {@notExpr} | Comp
    Type Analyzer::notExpr() {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        if (!check(TokenType::Not)) {
            return comp();
        }
        const Token &op = take();
        const Type operand = notExpr();
        if (isError(operand)) {
            return operand;
        }
        if (isBool(operand)) {
            return scalarType(Scalar::Bool);  // only a single bool can be negated
        }
        error(op, "invalid operand to 'not' ('" + typeName(operand) + "')");
        return Type{};
    }

    // Comp -> Sum {CompP.in = Sum.type} CompP
    Type Analyzer::comp() {
        const Type left = sum();
        return compP(left);
    }

    // CompP -> < Sum {@comparison} | > Sum | <= Sum | >= Sum | IS {CompP2.in, CompP2.op} CompP2 | ε
    Type Analyzer::compP(const Type &in) {
        switch (peek().type) {
        case TokenType::Less:
        case TokenType::Greater:
        case TokenType::LessEq:
        case TokenType::GreaterEq: {
            const Token &op = take();
            const Type right = sum();
            return comparison(in, right, op);
        }
        case TokenType::Is: {
            const Token &op = take();
            return compP2(in, op);
        }
        default: return in;
        }
    }

    // CompP2 -> Sum {@comparison} | NOT Sum {@comparison}
    Type Analyzer::compP2(const Type &in, const Token &op) {
        if (check(TokenType::Not)) {
            take();
        }
        const Type right = sum();
        return comparison(in, right, op);
    }

    // Sum -> Product {SumP.in = Product.type} SumP
    Type Analyzer::sum() {
        const Type left = product();
        return sumP(left);
    }

    // SumP -> PLUSMINUS Product {SumP1.in = @arithmetic(SumP.in, Product.type)} SumP1 | ε
    Type Analyzer::sumP(const Type &in) {
        if (!check(TokenType::PlusMinus)) {
            return in;
        }
        const Token &op = take();
        const Type right = product();
        return sumP(arithmetic(in, right, op));
    }

    // Product -> Operand {ProductP.in = Operand.type} ProductP
    Type Analyzer::product() {
        const Type left = operand();
        return productP(left);
    }

    // ProductP -> STAR_SLASH_MOD Operand {ProductP1.in = @arithmetic(...)} ProductP1
    //           | .* Operand ... | ./ Operand ... | ε
    Type Analyzer::productP(const Type &in) {
        switch (peek().type) {
        case TokenType::StarSlashMod:
        case TokenType::DotStar:
        case TokenType::DotSlash:     {
            const Token &op = take();
            const Type right = operand();
            return productP(arithmetic(in, right, op));
        }
        default: return in;
        }
    }

    // Operand -> PLUSMINUS Operand1 {@operand} | IndexedData
    Type Analyzer::operand() {
        const NestingGuard guard(nesting);
        if (nesting > kMaxNesting) {
            tooDeep();
        }
        if (!check(TokenType::PlusMinus)) {
            return indexedData();
        }
        const Token &op = take();
        Type result = operand();
        if (isError(result)) {
            return result;
        }
        if (!hasNumbers(result)) {
            error(op, "invalid operand to unary '" + op.value + "' ('" + typeName(result) + "')");
            return Type{};
        }
        if (result.kind == TypeKind::Scalar) {
            result.scalar = widen(result.scalar);  // a vector or matrix keeps its type
        }
        if (op.value != "-") {
            return result;
        }
        for (Constant &value : result.values) {
            if (value.real) {
                value.number = -value.number;
                continue;
            }
            const Wide negated = -static_cast<Wide>(value.integer);
            if (!fitsWide(negated, result.scalar)) {
                warning(op, overflow(wideText(negated), result.scalar));
                result.values.clear();
                break;
            }
            value.integer = static_cast<long long>(negated);
        }
        return result;
    }

    // IndexedData -> Data {IndexedDataP.in = Data.type} IndexedDataP
    Type Analyzer::indexedData() {
        const Type left = data();
        return indexedDataP(left);
    }

    // IndexedDataP -> ' {@transpose} IndexedDataP1 | [ Expr ] {@subscript} IndexedDataP1 | ε
    Type Analyzer::indexedDataP(const Type &in) {
        switch (peek().type) {
        case TokenType::Transpose: {
            const Token &op = take();
            Type result = in;
            if (result.kind == TypeKind::Matrix) {
                std::swap(result.rows, result.cols);
                result.values.clear();  // the values are kept row by row
            } else if (!isError(result)) {
                error(op, "cannot transpose '" + typeName(result) + "'");
                result = Type{};
            }
            return indexedDataP(result);
        }
        case TokenType::LBracket: {
            const Token &bracket = take();
            const Type result = subscript(in, expr(), bracket);
            expect(TokenType::RBracket);
            return indexedDataP(result);
        }
        default: return in;
        }
    }

    // Data -> ID {DataP.name = ID} DataP | INT | FLOAT | STRING_LIT | BOOL_LIT | ( Expr )
    //       | [ Args ] {@arrayLiteral}
    Type Analyzer::data() {
        switch (peek().type) {
        case TokenType::Identifier: return dataP(take());
        case TokenType::Int:
        case TokenType::Float:
        case TokenType::StringLit:
        case TokenType::BoolLit:    return literal(take());
        case TokenType::LParen:     {
            take();
            const Type result = expr();
            expect(TokenType::RParen);
            return result;
        }
        case TokenType::LBracket: {
            const Token &bracket = take();
            const std::vector<Type> elements = args();
            expect(TokenType::RBracket);
            return arrayLiteral(bracket, elements);
        }
        default: fail("an expression");
        }
    }

    // DataP -> ( Args ) {@call(DataP.name, Args.types)} | ε {@use(DataP.name)}
    Type Analyzer::dataP(const Token &name) {
        if (!check(TokenType::LParen)) {
            return use(name);
        }
        take();
        const std::vector<Type> arguments = args();
        expect(TokenType::RParen);
        return call(name, arguments);
    }

    // Args -> ArgList | ε,  ArgList -> Expr ArgListP
    std::vector<Type> Analyzer::args() {
        std::vector<Type> types;
        if (startsExpression(peek().type)) {
            types.push_back(expr());
            argListP(types);
        }
        return types;
    }

    // ArgListP -> , Expr ArgListP | ε
    void Analyzer::argListP(std::vector<Type> &types) {
        if (check(TokenType::Comma)) {
            take();
            types.push_back(expr());
            argListP(types);
        }
    }

    // ---------------------------------------------------------------- action symbols

    void Analyzer::checkMain() {
        if (end.line != 0 && functions.count("main") == 0) {
            error(end, "program has no 'main' function");
        }
    }

    void Analyzer::define(const Token &name, const Function &signature) {
        if (name.value == "main" &&
            (!signature.params.empty() || signature.result.kind != TypeKind::Scalar ||
             signature.result.scalar != Scalar::I32)) {
            error(name, "'main' must have no parameters and return 'i32'");
        }
        const auto previous = functions.find(name.value);
        if (previous != functions.end()) {
            error(name, "redefinition of function '" + name.value + "'");
            diagnose(Severity::Note, previous->second.line, previous->second.column,
                     name.value.size(), "'" + name.value + "' was first defined here");
            return;
        }
        functions.emplace(name.value, signature);
    }

    std::optional<std::size_t> Analyzer::dimension(const Token &size) {
        // strtoull gives ULLONG_MAX for a value that does not fit, which is also too large
        const unsigned long long value = std::strtoull(size.value.c_str(), nullptr, 10);
        if (value == 0) {
            error(size, "dimension must be a positive integer");
            return std::nullopt;
        }
        if (value > INT32_MAX) {
            error(size, "dimension is too large");
            return std::nullopt;
        }
        return static_cast<std::size_t>(value);
    }

    void Analyzer::declare(const Type &declared, const Token &name, SymbolKind kind) {
        if (const Symbol *previous = symbols.lookupCurrent(name.value)) {
            error(name, "redeclaration of '" + name.value + "'");
            diagnose(Severity::Note, previous->line, previous->column, name.value.size(),
                     "'" + name.value + "' was first declared here");
            return;
        }
        symbols.declare(
            Symbol{name.value, kind, declared, symbols.level(), name.line, name.column});
    }

    Type Analyzer::use(const Token &name) {
        const Symbol *symbol = symbols.lookup(name.value);
        if (symbol != nullptr) {
            return symbol->type;
        }
        if (functions.count(name.value) != 0) {  // variables and functions share one namespace
            error(name, "'" + name.value + "' is a function, not a variable");
        } else {
            error(name, "use of undeclared identifier '" + name.value + "'");
        }
        return Type{};
    }

    void Analyzer::convert(const Type &from, const Type &to, const Token &where,
                           const std::string &context) {
        if (isError(from) || isError(to)) {
            return;
        }
        const bool boolAndNumber = (from.scalar == Scalar::Bool) != (to.scalar == Scalar::Bool);
        if (!sameShape(from, to) || (from.kind != TypeKind::String && boolAndNumber)) {
            error(where,
                  "cannot convert '" + typeName(from) + "' to '" + typeName(to) + "'" + context);
            return;
        }
        if (from.kind == TypeKind::String) {
            return;
        }
        if (!from.values.empty()) {
            // a constant is judged by its value, not by its type
            for (const Constant &value : from.values) {
                if (!fits(value, to.scalar)) {
                    warning(where, "constant " + constantText(value) + " does not fit in '" +
                                       scalarName(to.scalar) + "'" + context);
                    return;
                }
            }
            return;
        }
        if (!narrowing(from.scalar, to.scalar)) {
            return;
        }
        std::string effect = "may lose precision";  // a float to a float, an integer to a float
        if (isFloat(from.scalar) && !isFloat(to.scalar)) {
            effect = "truncates";
        } else if (!isFloat(to.scalar)) {
            effect = "may truncate";  // an integer to a narrower integer
        }
        warning(where, "implicit conversion from '" + typeName(from) + "' to '" + typeName(to) +
                           "' " + effect + context);
    }

    void Analyzer::assign(const Type &target, const Token &name, const Token &op,
                          const Type &value) {
        Type stored = value;
        if (op.value != "=") {
            Token arithmeticOp = op;
            arithmeticOp.value.pop_back();  // x += e is checked as x = x + e
            stored = arithmetic(target, value, arithmeticOp);
        }
        convert(stored, target, name, " in assignment to '" + name.value + "'");
    }

    void Analyzer::condition(const Type &type, const Token &keyword) {
        if (isError(type) || isBool(type)) {
            return;
        }
        error(keyword, "condition must be 'bool', got '" + typeName(type) + "'");
    }

    void Analyzer::caseLabel(const Type &subject, const CaseLabel &label, Labels &labels) {
        const Token &at = *label.token;
        const std::string &text = label.text;
        const Type &type = label.type;
        bool checked = !isError(subject) && !isError(type);
        const bool floatForInteger = isInteger(subject) && isNumber(type) && isFloat(type.scalar);
        if (checked && (!comparable(subject, type) || floatForInteger)) {
            diagnose(Severity::Error, at.line, at.column, text.size(),
                     "case label '" + text + "' cannot be compared with '" + typeName(subject) +
                         "'");
            checked = false;
        }
        if (!checked) {
            return;
        }
        std::string key = "s" + text;  // a string is its own value
        if (isNumber(subject)) {
            Constant number = type.values[0];
            if (label.negative) {
                number.integer = -number.integer;
                number.number = -number.number;
            }
            if (!fits(number, subject.scalar)) {
                diagnose(Severity::Warning, at.line, at.column, text.size(),
                         "constant " + constantText(number) + " does not fit in '" +
                             typeName(subject) + "' in case label");
            }
            if (isFloat(subject.scalar)) {
                // compared as reals, so 1 and 1.0 are the same label
                const double exact = real(number) == 0.0 ? 0.0 : real(number);
                std::ostringstream bits;
                bits << std::hexfloat << exact;
                key = "f" + bits.str();
            } else {
                key = "i" + std::to_string(number.integer);
            }
        } else if (isBool(subject)) {
            key = "b" + std::to_string(type.values[0].integer);
        }
        const auto previous = labels.find(key);
        if (previous != labels.end()) {
            diagnose(Severity::Error, at.line, at.column, text.size(),
                     "duplicate case label '" + text + "'");
            diagnose(Severity::Note, previous->second.token.line, previous->second.token.column,
                     previous->second.length, "first used here");
        } else {
            labels.emplace(key, Label{at, text.size()});
        }
    }

    Type Analyzer::call(const Token &name, const std::vector<Type> &arguments) {
        if (symbols.lookup(name.value) != nullptr) {  // a variable hides a function
            error(name, "called object '" + name.value + "' is not a function");
            return Type{};
        }
        if (name.value == "main") {
            error(name, "'main' cannot be called");
            return Type{};
        }
        const auto found = functions.find(name.value);
        if (found == functions.end()) {
            error(name, "call to undeclared function '" + name.value + "'");
            return Type{};
        }
        const Function &callee = found->second;
        if (arguments.size() != callee.params.size()) {
            const std::size_t count = callee.params.size();
            error(name, "'" + name.value + "' expects " + std::to_string(count) +
                            (count == 1 ? " argument" : " arguments") + ", got " +
                            std::to_string(arguments.size()));
            return callee.result;
        }
        for (std::size_t i = 0; i < arguments.size(); ++i) {
            convert(arguments[i], callee.params[i], name,
                    " in argument " + std::to_string(i + 1) + " of '" + name.value + "'");
        }
        return callee.result;
    }

    Type Analyzer::subscript(const Type &array, const Type &index, const Token &bracket) {
        if (!isError(index) && !isInteger(index)) {
            error(bracket, "index must be an integer, got '" + typeName(index) + "'");
        }
        if (!isError(array) && !isArray(array)) {
            error(bracket, "cannot subscript '" + typeName(array) + "'");
        }
        return element(array);
    }

    Type Analyzer::arrayLiteral(const Token &bracket, const std::vector<Type> &elements) {
        if (elements.empty()) {
            error(bracket, "empty array literal");
            return Type{};
        }
        const Type &first = elements[0];
        Type result = first;
        bool known = true;  // every element is a constant
        std::vector<Constant> values;
        for (const Type &item : elements) {
            if (isError(item)) {
                return Type{};
            }
            const bool fitsShape = item.kind == first.kind && hasBools(item) == hasBools(first) &&
                                   sameSize(item.cols, first.cols);
            if (!fitsShape || (item.kind != TypeKind::Scalar && item.kind != TypeKind::Vector)) {
                error(bracket, "invalid element '" + typeName(item) + "' in array literal");
                return Type{};
            }
            result.scalar = std::max(result.scalar, item.scalar);
            result.cols = std::max(result.cols, item.cols);
            known = known && !item.values.empty();
            if (known) {
                values.insert(values.end(), item.values.begin(), item.values.end());
            }
        }
        result.values = known ? values : std::vector<Constant>{};
        if (first.kind == TypeKind::Scalar) {
            result.kind = TypeKind::Vector;  // scalars make a vector
            result.cols = elements.size();
        } else {
            result.kind = TypeKind::Matrix;  // vectors are the rows of a matrix
            result.rows = elements.size();
        }
        return result;
    }

    Type Analyzer::literal(const Token &token) {
        if (token.type == TokenType::BoolLit) {
            Type result = scalarType(Scalar::Bool);
            result.values.push_back(Constant{false, token.value == "true" ? 1 : 0, 0.0});
            return result;
        }
        if (token.type == TokenType::StringLit) {
            Type result;
            result.kind = TypeKind::String;
            return result;
        }
        if (token.type == TokenType::Float) {
            Type result = scalarType(Scalar::F64);
            result.values.push_back(Constant{true, 0, std::strtod(token.value.c_str(), nullptr)});
            return result;
        }
        // strtoull gives ULLONG_MAX for a value that does not fit, which is also too large
        const unsigned long long value = std::strtoull(token.value.c_str(), nullptr, 10);
        if (value > INT64_MAX) {
            error(token, "integer literal is too large");
            return Type{};
        }
        Type result = scalarType(value <= INT32_MAX ? Scalar::I32 : Scalar::I64);
        result.values.push_back(Constant{false, static_cast<long long>(value), 0.0});
        return result;
    }

    Type Analyzer::logical(const Type &left, const Type &right, const Token &op) {
        if (isError(left) || isError(right)) {
            return Type{};
        }
        if (isBool(left) && isBool(right)) {
            return scalarType(Scalar::Bool);  // only single bools, never vectors or matrices
        }
        return invalidOperands(left, right, op);
    }

    Type Analyzer::comparison(const Type &left, const Type &right, const Token &op) {
        if (isError(left) || isError(right)) {
            return Type{};
        }
        // only scalars and strings are compared; vectors and matrices are not
        const bool numbers = isNumber(left) && isNumber(right);
        const bool strings = left.kind == TypeKind::String && right.kind == TypeKind::String;
        const bool bools = isBool(left) && isBool(right) && op.type == TokenType::Is;
        if (numbers || strings || bools) {
            return scalarType(Scalar::Bool);
        }
        return invalidOperands(left, right, op);
    }

    Type Analyzer::arithmetic(const Type &left, const Type &right, const Token &op) {
        if (isError(left) || isError(right)) {
            return Type{};
        }
        const std::string name = spelling(op);
        if (name == "+" && left.kind == TypeKind::String && right.kind == TypeKind::String) {
            return left;
        }
        const bool scalars = left.kind == TypeKind::Scalar && right.kind == TypeKind::Scalar;
        const bool elementwise = name == "+" || name == "-" || name == ".*" || name == "./";
        Type result;
        if (!hasNumbers(left) || !hasNumbers(right)) {
            return invalidOperands(left, right, op);
        } else if (scalars && name != ".*" && name != "./") {
            if (name == "%" && !(isInteger(left) && isInteger(right))) {
                return invalidOperands(left, right, op);
            }
            result = left;  // two numbers
        } else if (elementwise && isArray(left) && left.kind == right.kind) {
            if (!sameShape(left, right)) {
                return dimensionMismatch(left, right, op);
            }
            result = merge(left, right);  // element by element
        } else if ((name == "*" || name == "/") && isArray(left) &&
                   right.kind == TypeKind::Scalar) {
            result = left;  // every element times or divided by a number
        } else if (name == "*" && left.kind == TypeKind::Scalar && isArray(right)) {
            result = right;  // a number times every element
        } else if (name == "*" && left.kind == TypeKind::Matrix && right.kind == TypeKind::Matrix) {
            if (!sameSize(left.cols, right.rows)) {
                return dimensionMismatch(left, right, op);
            }
            result = left;  // (r x k) * (k x c) is r x c
            result.cols = right.cols;
        } else if (name == "*" && left.kind == TypeKind::Matrix && right.kind == TypeKind::Vector) {
            if (!sameSize(left.cols, right.cols)) {
                return dimensionMismatch(left, right, op);
            }
            result = right;  // (r x k) * (k) is a vector of r
            result.cols = left.rows;
        } else {
            return invalidOperands(left, right, op);
        }
        result.scalar = common(left.scalar, right.scalar);
        result.values.clear();

        const bool divides = name == "/" || name == "%";
        const bool zero =
            right.kind == TypeKind::Scalar && !right.values.empty() && isZero(right.values[0]);
        if (divides && zero) {
            warning(op, "division by zero");
        }
        if (!scalars || left.values.empty() || right.values.empty() || (divides && zero)) {
            return result;  // only arithmetic on two scalar constants is done now
        }
        const Constant &a = left.values[0];
        const Constant &b = right.values[0];
        if (isFloat(result.scalar)) {
            const double x = real(a);
            const double y = real(b);
            double value = x / y;
            if (name == "+") {
                value = x + y;
            } else if (name == "-") {
                value = x - y;
            } else if (name == "*") {
                value = x * y;
            }
            const Constant folded{true, 0, value};
            if (fits(folded, result.scalar)) {
                result.values.push_back(folded);
            } else {
                warning(op, overflow(constantText(folded), result.scalar));
            }
            return result;
        }
        const Wide x = a.integer;
        const Wide y = b.integer;
        Wide value = x % y;
        if (name == "+") {
            value = x + y;
        } else if (name == "-") {
            value = x - y;
        } else if (name == "*") {
            value = x * y;
        } else if (name == "/") {
            value = x / y;
        }
        if (fitsWide(value, result.scalar)) {
            result.values.push_back(Constant{false, static_cast<long long>(value), 0.0});
        } else {
            warning(op, overflow(wideText(value), result.scalar));
        }
        return result;
    }

    Type Analyzer::invalidOperands(const Type &left, const Type &right, const Token &op) {
        error(op, "invalid operands to '" + spelling(op) + "' ('" + typeName(left) + "' and '" +
                      typeName(right) + "')");
        return Type{};
    }

    Type Analyzer::dimensionMismatch(const Type &left, const Type &right, const Token &op) {
        error(op, "dimension mismatch in '" + spelling(op) + "' ('" + typeName(left) + "' and '" +
                      typeName(right) + "')");
        return Type{};
    }

}  // namespace octac::combined
