#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "diagnostic.hpp"
#include "lexer.hpp"

using ms::TokenType;

namespace {

std::vector<TokenType> typesOf(const std::string& src) {
    std::vector<TokenType> out;
    for (const ms::Token& t : ms::lex(src).tokens) {
        out.push_back(t.type);
    }
    return out;
}

}  // namespace

TEST_CASE("empty input yields only Eof") {
    const auto r = ms::lex("");
    REQUIRE(r.tokens.size() == 1);
    CHECK(r.tokens[0].type == TokenType::Eof);
    CHECK(r.diagnostics.empty());
}

TEST_CASE("punctuation and operators") {
    const std::vector<TokenType> expected = {
        TokenType::LeftParen,  TokenType::RightParen,   TokenType::LeftBrace, TokenType::RightBrace,
        TokenType::LeftBracket, TokenType::RightBracket, TokenType::Comma,     TokenType::Semicolon,
        TokenType::Colon,      TokenType::Dot,          TokenType::Plus,      TokenType::Minus,
        TokenType::Star,       TokenType::Slash,        TokenType::Percent,   TokenType::Eof};
    CHECK(typesOf("( ) { } [ ] , ; : . + - * / %") == expected);
}

TEST_CASE("one and two character operators") {
    const std::vector<TokenType> expected = {
        TokenType::Bang,    TokenType::BangEqual,    TokenType::Equal,        TokenType::EqualEqual,
        TokenType::Less,    TokenType::LessEqual,    TokenType::Greater,      TokenType::GreaterEqual,
        TokenType::Eof};
    CHECK(typesOf("! != = == < <= > >=") == expected);
}

TEST_CASE("keywords versus identifiers") {
    const std::vector<TokenType> expected = {
        TokenType::Let,   TokenType::Fn,     TokenType::If,   TokenType::Else,  TokenType::While,
        TokenType::For,   TokenType::In,     TokenType::Return, TokenType::True, TokenType::False,
        TokenType::Nil,   TokenType::And,    TokenType::Or,   TokenType::Print, TokenType::Identifier,
        TokenType::Identifier, TokenType::Eof};
    CHECK(typesOf("let fn if else while for in return true false nil and or print letter _x1") == expected);
}

TEST_CASE("numbers") {
    const auto r = ms::lex("42 3.14 0 007");
    REQUIRE(r.tokens.size() == 5);
    CHECK(r.tokens[0].number == doctest::Approx(42.0));
    CHECK(r.tokens[1].number == doctest::Approx(3.14));
    CHECK(r.tokens[2].number == doctest::Approx(0.0));
    CHECK(r.tokens[3].number == doctest::Approx(7.0));
    CHECK(r.diagnostics.empty());
}

TEST_CASE("a dot not followed by a digit is a separate token") {
    const std::vector<TokenType> expected = {TokenType::Number, TokenType::Dot, TokenType::Identifier,
                                             TokenType::Eof};
    CHECK(typesOf("1.foo") == expected);
}

TEST_CASE("number glued to an identifier is an error") {
    const auto r = ms::lex("12abc + 1");
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].message == "invalid number literal '12abc'");
    CHECK(r.diagnostics[0].span.column == 1);
    CHECK(r.diagnostics[0].span.length == 5);
    // scanning continues after the bad literal
    CHECK(r.tokens.size() == 3);
}

TEST_CASE("string literals and escapes") {
    const auto r = ms::lex(R"("hi\n\t\"q\"\\")");
    REQUIRE(r.tokens.size() == 2);
    CHECK(r.tokens[0].type == TokenType::String);
    CHECK(r.tokens[0].text == "hi\n\t\"q\"\\");
    CHECK(r.diagnostics.empty());
}

TEST_CASE("unterminated string reports its start and keeps lexing the next line") {
    const auto r = ms::lex("let s = \"abc\nlet x = 1;");
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].message == "unterminated string literal");
    CHECK(r.diagnostics[0].span.line == 1);
    CHECK(r.diagnostics[0].span.column == 9);
    // the second line is still tokenized: let x = 1 ; plus `let s =` and Eof
    CHECK(r.tokens.size() == 3 + 5 + 1);
}

TEST_CASE("unknown escape sequence") {
    const auto r = ms::lex(R"("a\qb")");
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].message == "unknown escape sequence '\\q'");
    CHECK(r.diagnostics[0].span.column == 3);
}

TEST_CASE("unexpected characters are reported all at once") {
    const auto r = ms::lex("let a = 1 @ 2 # 3;");
    REQUIRE(r.diagnostics.size() == 2);
    CHECK(r.diagnostics[0].message == "unexpected character '@'");
    CHECK(r.diagnostics[1].message == "unexpected character '#'");
}

TEST_CASE("single ampersand suggests 'and'") {
    const auto r = ms::lex("a & b");
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].hint.find("and") != std::string::npos);
}

TEST_CASE("comments are skipped") {
    const std::vector<TokenType> expected = {TokenType::Number, TokenType::Number, TokenType::Eof};
    CHECK(typesOf("1 // one\n// whole line\n2 // tail") == expected);
}

TEST_CASE("positions are line and column based") {
    const auto r = ms::lex("let x\n  = 5;");
    REQUIRE(r.tokens.size() == 6);
    CHECK(r.tokens[0].span.line == 1);
    CHECK(r.tokens[0].span.column == 1);
    CHECK(r.tokens[1].span.column == 5);
    CHECK(r.tokens[2].span.line == 2);
    CHECK(r.tokens[2].span.column == 3);
    CHECK(r.tokens[3].span.column == 5);
    CHECK(r.tokens[3].span.offset == 10);
}

TEST_CASE("columns count code points, not bytes") {
    const auto r = ms::lex("\"\xD0\xBF\xD1\x80\" x");  // "пр" x
    REQUIRE(r.tokens.size() == 3);
    CHECK(r.tokens[1].span.column == 6);
}

TEST_CASE("diagnostic rendering underlines the span") {
    const std::string src = "let a = 1 @ 2;";
    const auto r = ms::lex(src);
    REQUIRE(r.diagnostics.size() == 1);
    const std::string text = ms::renderDiagnostic(r.diagnostics[0], src, "t.ms");
    const std::string expected =
        "error: unexpected character '@'\n"
        " --> t.ms:1:11\n"
        "  |\n"
        "1 | let a = 1 @ 2;\n"
        "  |           ^\n";
    CHECK(text == expected);
}

TEST_CASE("diagnostic rendering handles a multi-digit line number and help text") {
    const std::string src = "\n\n\n\n\n\n\n\n\nx & y";
    const auto r = ms::lex(src);
    REQUIRE(r.diagnostics.size() == 1);
    const std::string text = ms::renderDiagnostic(r.diagnostics[0], src, "t.ms");
    CHECK(text.find("10 | x & y\n") != std::string::npos);
    CHECK(text.find("   |   ^\n") != std::string::npos);
    CHECK(text.find("= help: logical and is spelled 'and'") != std::string::npos);
}
