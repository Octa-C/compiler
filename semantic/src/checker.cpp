#include "checker.hpp"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace octac::semantic {

    using lexer::Token;
    using lexer::TokenType;
    using parser::ParseNode;

    namespace {

        /// A 128-bit integer, wide enough to hold any sum, difference or product of two i64.
        __extension__ typedef __int128 Wide;
        /// The unsigned 128-bit integer, to print a Wide.
        __extension__ typedef unsigned __int128 UnsignedWide;

        /**
         * @brief Tells whether a node is a leaf holding a token of a given type.
         *
         * @param node The node to test.
         * @param type The token type to look for.
         * @return true if @p node is a leaf whose token has type @p type.
         */
        bool isToken(const ParseNode &node, TokenType type) {
            return node.isLeaf() && node.token().type == type;
        }

        /**
         * @brief Spells a token as it is written in the source.
         *
         * Keyword and punctuation tokens have an empty value, so their spelling comes from the
         * token type. The length of the spelling is the length of the underline in a diagnostic.
         *
         * @param token Any token.
         * @return The token as it is written.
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
            default: return token.value;  // identifiers, literals, SCALAR and the other operators
            }
        }

        /**
         * @brief Writes a 128-bit integer in decimal.
         *
         * @param value The integer.
         * @return Its digits, with a leading minus sign when it is negative.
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
         *
         * @param value The integer.
         * @param scalar The type it should be stored in.
         * @return true if the value is kept exactly.
         */
        bool fitsWide(Wide value, Scalar scalar) {
            if (value < LLONG_MIN || value > LLONG_MAX) {
                return false;
            }
            return fits(Constant{false, static_cast<long long>(value), 0.0}, scalar);
        }

        /**
         * @brief Writes the message for a constant result that does not fit its type.
         *
         * @param value The result, as text.
         * @param scalar Its type.
         * @return The message.
         */
        std::string overflow(const std::string &value, Scalar scalar) {
            return "overflow in constant expression: " + value + " does not fit in '" +
                   scalarName(scalar) + "'";
        }

        /**
         * @brief Gives the value of a constant as a double.
         *
         * @param value The constant.
         * @return Its value; an integer is converted.
         */
        double real(const Constant &value) {
            return value.real ? value.number : static_cast<double>(value.integer);
        }

        /**
         * @brief Tells whether a constant is zero.
         *
         * @param value The constant.
         * @return true for 0 and 0.0.
         */
        bool isZero(const Constant &value) {
            return value.real ? value.number == 0.0 : value.integer == 0;
        }

    }  // namespace

    Checker::Checker(utils::DiagnosticReporter &diagnostics) : reporter(diagnostics) {
    }

    void Checker::error(const Token &at, const std::string &message) {
        reporter.error(at.line, at.column, spelling(at).size(), message);
    }

    void Checker::warning(const Token &at, const std::string &message) {
        reporter.warning(at.line, at.column, spelling(at).size(), message);
    }

    void Checker::check(const ParseNode &program) {
        function(program);
    }

    // Program, ProgramP: FUNCTION ID ( Params ) -> Type { Stmts } ProgramP
    void Checker::function(const ParseNode &node) {
        if (node.children.empty()) {
            return;
        }
        current = node.children[1].token().value;
        returnType = type(node.children[6]);
        symbols.enterScope();
        params(node.children[3]);
        stmts(node.children[8]);
        symbols.exitScope();
        function(node.children[10]);
    }

    // Params: ParamList | ε, ParamList: Type ID ParamListP, ParamListP: , Type ID ParamListP | ε
    void Checker::params(const ParseNode &node) {
        if (node.children.empty()) {
            return;
        }
        const ParseNode *list = &node.children[0];
        while (!list->children.empty()) {
            // a ParamListP starts with a comma, a ParamList does not
            const std::size_t first = isToken(list->children[0], TokenType::Comma) ? 1 : 0;
            declare(type(list->children[first]), list->children[first + 1].token());
            list = &list->children[first + 2];
        }
    }

    // Type: SCALAR | STRING | VECTOR < SCALAR TypeP | MATRIX < SCALAR TypeP2
    // TypeP: > | , INT >     TypeP2: > | , INT , INT >
    Type Checker::type(const ParseNode &node) {
        const Token &first = node.children[0].token();
        Type result;
        if (first.type == TokenType::String) {
            result.kind = TypeKind::String;
            return result;
        }
        if (first.type == TokenType::Scalar) {
            result.kind = TypeKind::Scalar;
            result.scalar = scalarFromName(first.value);
            return result;
        }
        result.scalar = scalarFromName(node.children[2].token().value);
        const ParseNode &sizes = node.children[3];
        if (first.type == TokenType::Vector) {
            result.kind = TypeKind::Vector;
            if (sizes.children.size() > 1) {
                result.cols = dimension(sizes.children[1]);
            }
        } else {
            result.kind = TypeKind::Matrix;
            if (sizes.children.size() > 1) {
                result.rows = dimension(sizes.children[1]);
                result.cols = dimension(sizes.children[3]);
            }
        }
        return result;
    }

    std::size_t Checker::dimension(const ParseNode &node) {
        const Token &size = node.token();
        // strtoull gives ULLONG_MAX for a value that does not fit, which is also too large
        const unsigned long long value = std::strtoull(size.value.c_str(), nullptr, 10);
        if (value == 0) {
            error(size, "dimension must be a positive integer");
            return 0;
        }
        if (value > INT32_MAX) {
            error(size, "dimension is too large");
            return 0;
        }
        return static_cast<std::size_t>(value);
    }

    void Checker::declare(const Type &declared, const Token &name) {
        if (const Symbol *previous = symbols.lookupCurrent(name.value)) {
            error(name, "redeclaration of '" + name.value + "'");
            reporter.note(previous->line, previous->column, name.value.size(),
                          "'" + name.value + "' was first declared here");
            return;
        }
        symbols.declare(Symbol{name.value, declared, name.line, name.column});
    }

    Type Checker::use(const Token &name) {
        const Symbol *symbol = symbols.lookup(name.value);
        if (symbol != nullptr) {
            return symbol->type;
        }
        error(name, "use of undeclared identifier '" + name.value + "'");
        return Type{};
    }

    void Checker::convert(const Type &from, const Type &to, const Token &where,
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

    void Checker::assign(const Type &target, const Token &name, const Token &op,
                         const Type &value) {
        Type stored = value;
        if (op.value != "=") {
            Token arithmeticOp = op;
            arithmeticOp.value.pop_back();  // x += e is checked as x = x + e
            stored = arithmetic(target, value, arithmeticOp);
        }
        convert(stored, target, name, " in assignment to '" + name.value + "'");
    }

    void Checker::block(const ParseNode &node) {
        symbols.enterScope();
        stmts(node);
        symbols.exitScope();
    }

    // Stmts: StmtsP, StmtsP: Stmt StmtsP | ε
    void Checker::stmts(const ParseNode &node) {
        const ParseNode *list = &node.children[0];
        while (!list->children.empty()) {
            stmt(list->children[0]);
            list = &list->children[1];
        }
    }

    void Checker::stmt(const ParseNode &node) {
        const ParseNode &first = node.children[0];
        if (!first.isLeaf()) {
            // Type ID = Expr ;  The initializer is checked before the name is declared.
            const Type declared = type(first);
            const Token &name = node.children[1].token();
            const Token &op = node.children[2].token();
            const Type value = expr(node.children[3]);
            if (op.value != "=") {
                error(op, "'" + op.value + "' cannot be used in a declaration");
            } else {
                convert(value, declared, name, " in initialization of '" + name.value + "'");
            }
            declare(declared, name);
            return;
        }
        const Token &keyword = first.token();  // IF, FOR, RETURN, ... or the ID of an assignment
        switch (keyword.type) {
        case TokenType::Identifier:  // ID StmtP
            stmtP(keyword, node.children[1]);
            break;
        case TokenType::If:  // IF ( Expr ) { Stmts } ElseIfs StmtP2
            expr(node.children[2]);
            block(node.children[5]);
            elseIfs(node.children[7]);
            if (!node.children[8].children.empty()) {  // ELSE { Stmts }
                block(node.children[8].children[2]);
            }
            break;
        case TokenType::For:  // FOR ( Type ID StmtP3
            forLoop(type(node.children[2]), node.children[3].token(), node.children[4]);
            break;
        case TokenType::Until:  // UNTIL ( Expr ) { Stmts }
            expr(node.children[2]);
            block(node.children[5]);
            break;
        case TokenType::Do:  // DO { Stmts } UNTIL ( Expr ) ;
            block(node.children[2]);
            expr(node.children[6]);
            break;
        case TokenType::CaseOf:  // CASEOF ( Expr ) { Cases StmtP4
            expr(node.children[2]);
            cases(node.children[5]);
            if (node.children[6].children.size() > 1) {  // DEFAULT : Stmts }
                block(node.children[6].children[2]);
            }
            break;
        case TokenType::Return:  // RETURN Expr ;
            convert(expr(node.children[1]), returnType, keyword,
                    " in return from '" + current + "'");
            break;
        default:  // BREAK ; and CONTINUE ;
            break;
        }
    }

    // StmtP: = Expr ; | [ Expr ] StmtP5 | ( Args ) ;
    // StmtP5: = Expr ; | [ Expr ] = Expr ;
    void Checker::stmtP(const Token &name, const ParseNode &node) {
        if (isToken(node.children[0], TokenType::LParen)) {
            args(node.children[1]);  // a call: function names are checked in a later commit
            return;
        }
        const Type target = use(name);
        if (isToken(node.children[0], TokenType::Assignment)) {
            assign(target, name, node.children[0].token(), expr(node.children[1]));
            return;
        }
        // ID [ Expr ] = Expr ;  or  ID [ Expr ] [ Expr ] = Expr ;
        const Type row = subscript(target, expr(node.children[1]), node.children[0].token());
        const ParseNode &rest = node.children[3];
        if (isToken(rest.children[0], TokenType::Assignment)) {
            assign(row, name, rest.children[0].token(), expr(rest.children[1]));
            return;
        }
        const Type cell = subscript(row, expr(rest.children[1]), rest.children[0].token());
        assign(cell, name, rest.children[3].token(), expr(rest.children[4]));
    }

    // StmtP3: = Expr ... Expr ) { Stmts } | IN Expr ) { Stmts }
    void Checker::forLoop(const Type &declared, const Token &name, const ParseNode &node) {
        symbols.enterScope();
        expr(node.children[1]);
        if (isToken(node.children[0], TokenType::Assignment)) {
            expr(node.children[3]);
        }
        declare(declared, name);
        stmts(node.children[node.children.size() - 2]);  // the Stmts before }
        symbols.exitScope();
    }

    // ElseIfs: ElseIfsP, ElseIfsP: ELSEIF ( Expr ) { Stmts } ElseIfsP | ε
    void Checker::elseIfs(const ParseNode &node) {
        const ParseNode *list = &node.children[0];
        while (!list->children.empty()) {
            expr(list->children[2]);
            block(list->children[5]);
            list = &list->children[7];
        }
    }

    // Cases: CasesP, CasesP: CASE CaseVal : Stmts CasesP | ε
    void Checker::cases(const ParseNode &node) {
        const ParseNode *list = &node.children[0];
        while (!list->children.empty()) {
            block(list->children[3]);
            list = &list->children[4];
        }
    }

    // Expr: AndExpr ExprP,  ExprP: OR AndExpr ExprP | ε
    Type Checker::expr(const ParseNode &node) {
        Type result = andExpr(node.children[0]);
        const ParseNode *rest = &node.children[1];
        while (!rest->children.empty()) {
            result = logical(result, andExpr(rest->children[1]), rest->children[0].token());
            rest = &rest->children[2];
        }
        return result;
    }

    // AndExpr: NotExpr AndExprP,  AndExprP: AND NotExpr AndExprP | ε
    Type Checker::andExpr(const ParseNode &node) {
        Type result = notExpr(node.children[0]);
        const ParseNode *rest = &node.children[1];
        while (!rest->children.empty()) {
            result = logical(result, notExpr(rest->children[1]), rest->children[0].token());
            rest = &rest->children[2];
        }
        return result;
    }

    // NotExpr: NOT NotExpr | Comp
    Type Checker::notExpr(const ParseNode &node) {
        if (!isToken(node.children[0], TokenType::Not)) {
            return comp(node.children[0]);
        }
        const Token &op = node.children[0].token();
        const Type operand = notExpr(node.children[1]);
        if (isError(operand)) {
            return operand;
        }
        if (isBool(operand)) {
            return scalarType(Scalar::Bool);  // only a single bool can be negated
        }
        error(op, "invalid operand to 'not' ('" + typeName(operand) + "')");
        return Type{};
    }

    // Comp: Sum CompP,  CompP: < Sum | > Sum | <= Sum | >= Sum | IS CompP2 | ε
    // CompP2: Sum | NOT Sum
    Type Checker::comp(const ParseNode &node) {
        const Type left = sum(node.children[0]);
        const ParseNode &rest = node.children[1];
        if (rest.children.empty()) {
            return left;
        }
        const Token &op = rest.children[0].token();
        if (op.type == TokenType::Is) {
            return comparison(left, sum(rest.children[1].children.back()), op);
        }
        return comparison(left, sum(rest.children[1]), op);
    }

    // Sum: Product SumP,  SumP: PLUSMINUS Product SumP | ε
    Type Checker::sum(const ParseNode &node) {
        Type result = product(node.children[0]);
        const ParseNode *rest = &node.children[1];
        while (!rest->children.empty()) {
            result = arithmetic(result, product(rest->children[1]), rest->children[0].token());
            rest = &rest->children[2];
        }
        return result;
    }

    // Product: Operand ProductP
    // ProductP: STAR_SLASH_MOD Operand ProductP | .* Operand ProductP | ./ Operand ProductP | ε
    Type Checker::product(const ParseNode &node) {
        Type result = operand(node.children[0]);
        const ParseNode *rest = &node.children[1];
        while (!rest->children.empty()) {
            result = arithmetic(result, operand(rest->children[1]), rest->children[0].token());
            rest = &rest->children[2];
        }
        return result;
    }

    // Operand: PLUSMINUS Operand | IndexedData
    Type Checker::operand(const ParseNode &node) {
        if (!isToken(node.children[0], TokenType::PlusMinus)) {
            return indexedData(node.children[0]);
        }
        const Token &op = node.children[0].token();
        Type result = operand(node.children[1]);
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

    // IndexedData: Data IndexedDataP
    // IndexedDataP: TRANSPOSE IndexedDataP | [ Expr ] IndexedDataP | ε
    Type Checker::indexedData(const ParseNode &node) {
        Type result = data(node.children[0]);
        const ParseNode *rest = &node.children[1];
        while (!rest->children.empty()) {
            const Token &op = rest->children[0].token();
            if (op.type == TokenType::Transpose) {
                if (result.kind == TypeKind::Matrix) {
                    std::swap(result.rows, result.cols);
                    result.values.clear();  // the values are kept row by row
                } else if (!isError(result)) {
                    error(op, "cannot transpose '" + typeName(result) + "'");
                    result = Type{};
                }
                rest = &rest->children[1];
            } else {
                result = subscript(result, expr(rest->children[1]), op);
                rest = &rest->children[3];
            }
        }
        return result;
    }

    // Data: ID DataP | INT | FLOAT | STRING_LIT | BOOL_LIT | ( Expr ) | [ Args ]
    // DataP: ( Args ) | ε
    Type Checker::data(const ParseNode &node) {
        const Token &first = node.children[0].token();
        switch (first.type) {
        case TokenType::Identifier:
            if (node.children[1].children.empty()) {
                return use(first);
            }
            args(node.children[1].children[1]);
            return Type{};  // calls are added in a later commit
        case TokenType::LParen:   return expr(node.children[1]);
        case TokenType::LBracket: return arrayLiteral(first, args(node.children[1]));
        default:                  return literal(first);
        }
    }

    // Args: ArgList | ε,  ArgList: Expr ArgListP,  ArgListP: , Expr ArgListP | ε
    std::vector<Type> Checker::args(const ParseNode &node) {
        std::vector<Type> result;
        if (node.children.empty()) {
            return result;
        }
        const ParseNode &list = node.children[0];
        result.push_back(expr(list.children[0]));
        const ParseNode *rest = &list.children[1];
        while (!rest->children.empty()) {
            result.push_back(expr(rest->children[1]));
            rest = &rest->children[2];
        }
        return result;
    }

    Type Checker::subscript(const Type &array, const Type &index, const Token &bracket) {
        if (!isError(index) && !isInteger(index)) {
            error(bracket, "index must be an integer, got '" + typeName(index) + "'");
        }
        if (!isError(array) && !isArray(array)) {
            error(bracket, "cannot subscript '" + typeName(array) + "'");
        }
        return element(array);
    }

    Type Checker::arrayLiteral(const Token &bracket, const std::vector<Type> &elements) {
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

    Type Checker::literal(const Token &token) {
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

    Type Checker::logical(const Type &left, const Type &right, const Token &op) {
        if (isError(left) || isError(right)) {
            return Type{};
        }
        if (isBool(left) && isBool(right)) {
            return scalarType(Scalar::Bool);  // only single bools, never vectors or matrices
        }
        return invalidOperands(left, right, op);
    }

    Type Checker::comparison(const Type &left, const Type &right, const Token &op) {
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

    Type Checker::arithmetic(const Type &left, const Type &right, const Token &op) {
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
        const bool zero = right.kind == TypeKind::Scalar && !right.values.empty() &&
                          isZero(right.values[0]);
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

    Type Checker::invalidOperands(const Type &left, const Type &right, const Token &op) {
        const std::string name = spelling(op);
        error(op, "invalid operands to '" + name + "' ('" + typeName(left) + "' and '" +
                      typeName(right) + "')");
        return Type{};
    }

    Type Checker::dimensionMismatch(const Type &left, const Type &right, const Token &op) {
        const std::string name = spelling(op);
        error(op, "dimension mismatch in '" + name + "' ('" + typeName(left) + "' and '" +
                      typeName(right) + "')");
        return Type{};
    }

}  // namespace octac::semantic
