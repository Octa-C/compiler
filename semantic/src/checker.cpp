#include "checker.hpp"

#include <string>

namespace octac::semantic {

    using lexer::Token;
    using lexer::TokenType;
    using parser::NonTerminal;
    using parser::ParseNode;

    namespace {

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
         * @brief Reads the size written in a vector or matrix type.
         *
         * @param node A leaf holding an INT token.
         * @return The value of the literal.
         */
        std::size_t dimension(const ParseNode &node) {
            return std::stoul(node.token().value);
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
            case TokenType::Return:    return "return";
            case TokenType::If:        return "if";
            case TokenType::ElseIf:    return "elseif";
            case TokenType::Until:     return "until";
            case TokenType::CaseOf:    return "caseof";
            case TokenType::Break:     return "break";
            case TokenType::Continue:  return "continue";
            case TokenType::In:        return "in";
            case TokenType::Or:        return "or";
            case TokenType::And:       return "and";
            case TokenType::Not:       return "not";
            case TokenType::Is:        return "is";
            case TokenType::RBrace:    return "}";
            case TokenType::LBracket:  return "[";
            case TokenType::Ellipsis:  return "...";
            case TokenType::Transpose: return "'";
            case TokenType::Less:      return "<";
            case TokenType::Greater:   return ">";
            case TokenType::LessEq:    return "<=";
            case TokenType::GreaterEq: return ">=";
            case TokenType::DotStar:   return ".*";
            case TokenType::DotSlash:  return "./";
            default: return token.value;  // identifiers, literals and the other operators
            }
        }

    }  // namespace

    Checker::Checker(utils::DiagnosticReporter &diagnostics) : reporter(diagnostics) {
    }

    void Checker::error(const Token &at, const std::string &message) {
        reporter.error(at.line, at.column, spelling(at).size(), message);
    }

    void Checker::check(const ParseNode &program) {
        function(program);
    }

    // Program, ProgramP: FUNCTION ID ( Params ) -> Type { Stmts } ProgramP
    void Checker::function(const ParseNode &node) {
        if (node.children.empty()) {
            return;
        }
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

    void Checker::declare(const Type &declared, const Token &name) {
        if (const Symbol *previous = symbols.lookupCurrent(name.value)) {
            error(name, "redeclaration of '" + name.value + "'");
            reporter.note(previous->line, previous->column, name.value.size(),
                          "'" + name.value + "' was first declared here");
            return;
        }
        symbols.declare(Symbol{name.value, declared, name.line, name.column});
    }

    void Checker::use(const Token &name) {
        if (symbols.lookup(name.value) == nullptr) {
            error(name, "use of undeclared identifier '" + name.value + "'");
        }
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
            expr(node.children[3]);
            declare(type(first), node.children[1].token());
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
            expr(node.children[1]);
            break;
        default:  // BREAK ; and CONTINUE ;
            break;
        }
    }

    // StmtP: = Expr ; | [ Expr ] StmtP5 | ( Args ) ;
    // StmtP5: = Expr ; | [ Expr ] = Expr ;
    void Checker::stmtP(const Token &name, const ParseNode &node) {
        if (isToken(node.children[0], TokenType::LParen)) {
            expr(node.children[1]);  // a call: function names are checked in a later commit
            return;
        }
        use(name);
        expr(node.children[1]);
        if (isToken(node.children[0], TokenType::LBracket)) {
            const ParseNode &rest = node.children[3];
            expr(rest.children[1]);
            if (isToken(rest.children[0], TokenType::LBracket)) {
                expr(rest.children[4]);
            }
        }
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

    // Data: ID DataP | literal | ( Expr ) | [ Args ],  DataP: ( Args ) | ε
    void Checker::expr(const ParseNode &node) {
        if (node.isLeaf()) {
            return;
        }
        if (node.symbol() == NonTerminal::Data &&
            isToken(node.children[0], TokenType::Identifier)) {
            const ParseNode &call = node.children[1];
            if (call.children.empty()) {
                use(node.children[0].token());
            } else {
                expr(call);  // a call: function names are checked in a later commit
            }
            return;
        }
        for (const ParseNode &child : node.children) {
            expr(child);
        }
    }

}  // namespace octac::semantic
