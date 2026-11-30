#include <sstream>
#include <vector>

#include "fixture.hpp"

using octac::lexer::TokenType;
using unit::Token;

namespace {

    /**
     * Scans a text, and gives the diagnostics through @p diagnostics.
     */
    std::vector<Token> scanWith(const std::string &text, std::string &diagnostics) {
        std::ostringstream out;
        octac::utils::DiagnosticReporter reporter("t.oc", text, out, false);
        octac::lexer::Scanner scanner(text, reporter);
        std::vector<Token> tokens = scanner.tokenize();
        diagnostics = out.str();
        return tokens;
    }

    /**
     * Scans a text and gives the token types, without the end of input.
     */
    std::vector<TokenType> typesOf(const std::string &text) {
        std::string ignored;
        std::vector<TokenType> types;
        for (const Token &token : scanWith(text, ignored)) {
            if (token.type != TokenType::CompilerEof) {
                types.push_back(token.type);
            }
        }
        return types;
    }

    /**
     * Scans a text that makes one token, and gives that token.
     */
    Token only(const std::string &text) {
        std::string diagnostics;
        const std::vector<Token> tokens = scanWith(text, diagnostics);
        CHECK_EQ(tokens.size(), 2u);
        CHECK_EQ(diagnostics, "");
        return tokens.front();
    }

}  // namespace

TEST(scanner_an_empty_text_gives_the_end_of_input) {
    std::string diagnostics;
    const std::vector<Token> tokens = scanWith("", diagnostics);
    CHECK_EQ(tokens.size(), 1u);
    CHECK(tokens[0].type == TokenType::CompilerEof);
}

TEST(scanner_whitespace_gives_no_token) {
    CHECK_EQ(typesOf(" \t\r\n  \n").size(), 0u);
}

TEST(scanner_keywords_are_not_identifiers) {
    CHECK(only("function").type == TokenType::Function);
    CHECK(only("for").type == TokenType::For);
    CHECK(only("do").type == TokenType::Do);
    CHECK(only("until").type == TokenType::Until);
    CHECK(only("if").type == TokenType::If);
    CHECK(only("else").type == TokenType::Else);
    CHECK(only("elseif").type == TokenType::ElseIf);
    CHECK(only("caseof").type == TokenType::CaseOf);
    CHECK(only("case").type == TokenType::Case);
    CHECK(only("default").type == TokenType::Default);
    CHECK(only("return").type == TokenType::Return);
    CHECK(only("break").type == TokenType::Break);
    CHECK(only("continue").type == TokenType::Continue);
    CHECK(only("and").type == TokenType::And);
    CHECK(only("or").type == TokenType::Or);
    CHECK(only("not").type == TokenType::Not);
    CHECK(only("is").type == TokenType::Is);
    CHECK(only("in").type == TokenType::In);
}

TEST(scanner_type_names) {
    for (const char *name : {"i16", "i32", "i64", "f16", "f32", "f64", "bool"}) {
        const Token token = only(name);
        CHECK(token.type == TokenType::Scalar);
        CHECK_EQ(token.value, name);
    }
    CHECK(only("vector").type == TokenType::Vector);
    CHECK(only("matrix").type == TokenType::Matrix);
    CHECK(only("string").type == TokenType::String);
}

TEST(scanner_bool_literals) {
    CHECK(only("true").type == TokenType::BoolLit);
    CHECK(only("false").type == TokenType::BoolLit);
}

TEST(scanner_identifiers) {
    const Token token = only("value_2");
    CHECK(token.type == TokenType::Identifier);
    CHECK_EQ(token.value, "value_2");
}

TEST(scanner_a_keyword_prefix_is_an_identifier) {
    CHECK(only("format").type == TokenType::Identifier);
    CHECK(only("functions").type == TokenType::Identifier);
    CHECK(only("i321").type == TokenType::Identifier);
}

TEST(scanner_integers_and_floats) {
    CHECK(only("0").type == TokenType::Int);
    CHECK(only("12345").type == TokenType::Int);
    CHECK(only("1.5").type == TokenType::Float);
    CHECK(only("2e3").type == TokenType::Float);
    CHECK(only("2E3").type == TokenType::Float);
    CHECK(only("2.5e-3").type == TokenType::Float);
    CHECK(only("2e+3").type == TokenType::Float);
}

TEST(scanner_a_literal_keeps_its_text) {
    CHECK_EQ(only("2.50").value, "2.50");
    CHECK_EQ(only("007").value, "007");
}

TEST(scanner_a_string_literal_keeps_its_quotes) {
    const Token token = only("\"hello world\"");
    CHECK(token.type == TokenType::StringLit);
    CHECK_EQ(token.value, "\"hello world\"");
    CHECK(only("\"\"").type == TokenType::StringLit);
}

TEST(scanner_punctuation) {
    const std::vector<TokenType> expected{
        TokenType::LBrace,    TokenType::RBrace,   TokenType::LParen,
        TokenType::RParen,    TokenType::LBracket, TokenType::RBracket,
        TokenType::Semicolon, TokenType::Comma,    TokenType::Colon};
    CHECK(typesOf("{ } ( ) [ ] ; , :") == expected);
}

TEST(scanner_punctuation_needs_no_spaces) {
    const std::vector<TokenType> expected{TokenType::LParen, TokenType::RParen, TokenType::LBrace,
                                          TokenType::RBrace};
    CHECK(typesOf("(){}") == expected);
}

TEST(scanner_the_longest_operator_wins) {
    CHECK(only("<").type == TokenType::Less);
    CHECK(only("<=").type == TokenType::LessEq);
    CHECK(only(">").type == TokenType::Greater);
    CHECK(only(">=").type == TokenType::GreaterEq);
    CHECK(only("->").type == TokenType::Arrow);
    CHECK(only("...").type == TokenType::Ellipsis);
    CHECK(only(".*").type == TokenType::DotStar);
    CHECK(only("./").type == TokenType::DotSlash);
}

TEST(scanner_assignment_operators_share_a_type) {
    for (const char *op : {"=", "+=", "-=", "*=", "/="}) {
        const Token token = only(op);
        CHECK(token.type == TokenType::Assignment);
        CHECK_EQ(token.value, op);
    }
}

TEST(scanner_arithmetic_operators_share_a_type) {
    CHECK(only("+").type == TokenType::PlusMinus);
    CHECK(only("-").type == TokenType::PlusMinus);
    CHECK(only("*").type == TokenType::StarSlashMod);
    CHECK(only("/").type == TokenType::StarSlashMod);
    CHECK(only("%").type == TokenType::StarSlashMod);
    CHECK(only("'").type == TokenType::Transpose);
}

TEST(scanner_an_expression_is_split_into_its_tokens) {
    const std::vector<TokenType> expected{TokenType::Identifier, TokenType::Assignment,
                                          TokenType::Identifier, TokenType::StarSlashMod,
                                          TokenType::Int,        TokenType::PlusMinus,
                                          TokenType::Float,      TokenType::Semicolon};
    CHECK(typesOf("x=y*2+3.5;") == expected);
}

TEST(scanner_positions_are_one_based) {
    std::string diagnostics;
    const std::vector<Token> tokens = scanWith("ab cd\n  ef", diagnostics);
    CHECK_EQ(tokens[0].line, 1u);
    CHECK_EQ(tokens[0].column, 1u);
    CHECK_EQ(tokens[1].line, 1u);
    CHECK_EQ(tokens[1].column, 4u);
    CHECK_EQ(tokens[2].line, 2u);
    CHECK_EQ(tokens[2].column, 3u);
}

TEST(scanner_the_end_of_input_has_a_position) {
    std::string diagnostics;
    const std::vector<Token> tokens = scanWith("ab\n", diagnostics);
    CHECK_EQ(tokens.back().line, 2u);
    CHECK_EQ(tokens.back().column, 1u);
}

TEST(scanner_next_keeps_giving_the_end_of_input) {
    std::ostringstream out;
    const std::string text = "x";
    octac::utils::DiagnosticReporter reporter("t.oc", text, out, false);
    octac::lexer::Scanner scanner(text, reporter);
    CHECK(scanner.next().type == TokenType::Identifier);
    CHECK(scanner.next().type == TokenType::CompilerEof);
    CHECK(scanner.next().type == TokenType::CompilerEof);
}

TEST(scanner_an_unknown_character_is_an_error_token_and_a_diagnostic) {
    std::string diagnostics;
    const std::vector<Token> tokens = scanWith("a @ b", diagnostics);
    CHECK_EQ(tokens.size(), 4u);
    CHECK(tokens[1].type == TokenType::CompilerError);
    CHECK_EQ(tokens[1].value, "@");
    CHECK_CONTAINS(diagnostics, "t.oc:1:3: error: unrecognized lexeme '@'");
}

TEST(scanner_goes_on_after_an_error) {
    std::string diagnostics;
    const std::vector<Token> tokens = scanWith("@ x # y", diagnostics);
    CHECK_EQ(tokens.size(), 5u);
    CHECK(tokens[1].type == TokenType::Identifier);
    CHECK(tokens[3].type == TokenType::Identifier);
}

TEST(scanner_an_unterminated_string_is_an_error) {
    std::string diagnostics;
    const std::vector<Token> tokens = scanWith("\"abc", diagnostics);
    CHECK(tokens[0].type == TokenType::CompilerError);
    CHECK_CONTAINS(diagnostics, "error: unrecognized lexeme");
}

TEST(scanner_a_string_does_not_continue_over_a_new_line) {
    std::string diagnostics;
    const std::vector<Token> tokens = scanWith("\"abc\ndef\"", diagnostics);
    CHECK(tokens[0].type == TokenType::CompilerError);
}

TEST(scanner_a_number_with_two_dots_is_an_error) {
    std::string diagnostics;
    scanWith("3..4", diagnostics);
    CHECK_CONTAINS(diagnostics, "error: unrecognized lexeme '..'");
}
