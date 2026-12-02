#include <doctest/doctest.h>

#include <string>

#include "ast_printer.hpp"
#include "diagnostic.hpp"
#include "parser.hpp"

namespace {

// Parses `src`, requires a clean parse and returns the S-expression dump.
std::string ast(const std::string& src) {
    const ms::ParseResult r = ms::parse(src);
    REQUIRE(r.diagnostics.empty());
    return ms::dump(r.program);
}

}  // namespace

TEST_CASE("multiplication binds tighter than addition") {
    CHECK(ast("1 + 2 * 3;") == "(+ 1 (* 2 3))");
    CHECK(ast("1 * 2 + 3;") == "(+ (* 1 2) 3)");
}

TEST_CASE("binary operators are left associative") {
    CHECK(ast("1 - 2 - 3;") == "(- (- 1 2) 3)");
    CHECK(ast("8 / 4 / 2;") == "(/ (/ 8 4) 2)");
}

TEST_CASE("parentheses override precedence") {
    CHECK(ast("(1 + 2) * 3;") == "(* (+ 1 2) 3)");
}

TEST_CASE("unary operators") {
    CHECK(ast("-a * !b;") == "(* (neg a) (! b))");
    CHECK(ast("--1;") == "(neg (neg 1))");
}

TEST_CASE("comparison, equality and logic precedence") {
    CHECK(ast("a < b == c < d;") == "(== (< a b) (< c d))");
    CHECK(ast("a or b and c;") == "(or a (and b c))");
    CHECK(ast("a and b or c;") == "(or (and a b) c)");
    CHECK(ast("a == b and c != d;") == "(and (== a b) (!= c d))");
}

TEST_CASE("assignment is right associative and accepts variables, indexes and fields") {
    CHECK(ast("a = b = 1;") == "(= a (= b 1))");
    CHECK(ast("a[0] = 1;") == "(= (index a 0) 1)");
    CHECK(ast("m.k = 2;") == "(= (index m \"k\") 2)");
}

TEST_CASE("calls, indexes and fields chain") {
    CHECK(ast("f(1)(2, 3);") == "(call (call f 1) 2 3)");
    CHECK(ast("a.b[1](x);") == "(call (index (index a \"b\") 1) x)");
    CHECK(ast("f();") == "(call f)");
}

TEST_CASE("list and map literals, trailing commas allowed") {
    CHECK(ast("[1, [2], ];") == "(list 1 (list 2))");
    CHECK(ast("[];") == "(list)");
    CHECK(ast("({a: 1, \"b\": 2,});") == "(map (a 1) (b 2))");
    CHECK(ast("({});") == "(map)");
}

TEST_CASE("a statement starting with a brace is a block") {
    CHECK(ast("{ 1; 2; }") == "(block 1 2)");
}

TEST_CASE("literals") {
    CHECK(ast("2.5;") == "2.5");
    CHECK(ast("\"a\\nb\";") == "\"a\\nb\"");
    CHECK(ast("true; false; nil;") == "true\nfalse\nnil");
}

TEST_CASE("let declarations") {
    CHECK(ast("let x = 1; let y;") == "(let x 1)\n(let y)");
}

TEST_CASE("if, else if and else") {
    CHECK(ast("if a { b; }") == "(if a (block b))");
    CHECK(ast("if a { b; } else { c; }") == "(if a (block b) (block c))");
    CHECK(ast("if a { b; } else if c { d; } else { e; }") == "(if a (block b) (if c (block d) (block e)))");
}

TEST_CASE("loops") {
    CHECK(ast("while a { b; }") == "(while a (block b))");
    CHECK(ast("for x in xs { print x; }") == "(for x xs (block (print x)))");
}

TEST_CASE("function declarations and function expressions") {
    CHECK(ast("fn add(a, b) { return a + b; }") == "(fn add (a b) (return (+ a b)))");
    CHECK(ast("fn f() { return; }") == "(fn f () (return))");
    CHECK(ast("let f = fn(x) { return x; };") == "(let f (fn (x) (return x)))");
    CHECK(ast("fn(x) { return x; }(1);") == "(call (fn (x) (return x)) 1)");
}

TEST_CASE("expression spans cover the whole expression") {
    const ms::ParseResult r = ms::parse("foo(1, 2);");
    REQUIRE(r.diagnostics.empty());
    REQUIRE(r.program.size() == 1);
    const auto& stmt = std::get<ms::ExprStmt>(r.program[0]->node);
    CHECK(stmt.expr->span.column == 1);
    CHECK(stmt.expr->span.length == 9);
}

TEST_CASE("missing semicolon is reported after the previous token") {
    const ms::ParseResult r = ms::parse("let x = 1\nprint x;");
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].message == "expected ';' after variable declaration");
    CHECK(r.diagnostics[0].span.line == 1);
    CHECK(r.diagnostics[0].span.column == 9);
    // the following statement was still parsed
    CHECK(r.program.size() == 1);
}

TEST_CASE("independent errors are all reported after recovery") {
    const ms::ParseResult r = ms::parse("let = 1;\nlet y = ;\nprint 3 +;\nprint 4;");
    REQUIRE(r.diagnostics.size() == 3);
    CHECK(r.diagnostics[0].message == "expected variable name after 'let'");
    CHECK(r.diagnostics[0].span.line == 1);
    CHECK(r.diagnostics[1].message == "expected expression, found ';'");
    CHECK(r.diagnostics[1].span.line == 2);
    CHECK(r.diagnostics[2].span.line == 3);
    CHECK(r.program.size() == 1);  // only `print 4;` survived
}

TEST_CASE("a stray closing brace does not hang the parser") {
    const ms::ParseResult r = ms::parse("} } print 1;");
    CHECK(r.diagnostics.size() == 2);
    CHECK(r.program.size() == 1);
}

TEST_CASE("return outside a function is a diagnostic but parsing continues") {
    const ms::ParseResult r = ms::parse("return 1;");
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].message == "'return' outside of a function");
    CHECK(r.program.size() == 1);
}

TEST_CASE("return inside a nested function body is fine") {
    CHECK(ast("fn f() { if true { return 1; } }") == "(fn f () (if true (block (return 1))))");
}

TEST_CASE("invalid assignment target") {
    const ms::ParseResult r = ms::parse("a + b = c;");
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].message == "invalid assignment target");
    CHECK(r.diagnostics[0].span.length == 5);
}

TEST_CASE("unterminated block points back to where it was opened") {
    const ms::ParseResult r = ms::parse("fn f() {\n  print 1;\n");
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].message == "expected '}' to close the block");
    CHECK(r.diagnostics[0].hint.find("line 1") != std::string::npos);
    CHECK(r.diagnostics[0].span.line == 2);
}

TEST_CASE("duplicate parameter names") {
    const ms::ParseResult r = ms::parse("fn f(a, a) { }");
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].message == "duplicate parameter 'a'");
}

TEST_CASE("lexical and syntax errors are merged in source order") {
    const ms::ParseResult r = ms::parse("let a = 1 @ 2;\nlet = 3;");
    REQUIRE(r.diagnostics.size() == 3);
    CHECK(r.diagnostics[0].message == "unexpected character '@'");
    CHECK(r.diagnostics[1].span.line == 1);
    CHECK(r.diagnostics[2].span.line == 2);
}

TEST_CASE("parse error rendering shows the line, a caret and the help text") {
    const std::string src = "let x = 1\nprint x;";
    const ms::ParseResult r = ms::parse(src);
    REQUIRE(r.diagnostics.size() == 1);
    const std::string expected =
        "error: expected ';' after variable declaration\n"
        " --> t.ms:1:9\n"
        "  |\n"
        "1 | let x = 1\n"
        "  | " + std::string(8, ' ') + "^\n"
        "  = help: add ';' at the end of the statement\n";
    CHECK(ms::renderDiagnostic(r.diagnostics[0], src, "t.ms") == expected);
}

TEST_CASE("empty program") {
    const ms::ParseResult r = ms::parse("  // nothing here\n");
    CHECK(r.diagnostics.empty());
    CHECK(r.program.empty());
}

TEST_CASE("break and continue") {
    CHECK(ast("while true { if a { break; } continue; }") == "(while true (block (if a (block (break))) (continue)))");
    CHECK(ast("for x in xs { break; }") == "(for x xs (block (break)))");
}

TEST_CASE("break and continue outside a loop are diagnostics") {
    const ms::ParseResult r = ms::parse("break;\ncontinue;");
    REQUIRE(r.diagnostics.size() == 2);
    CHECK(r.diagnostics[0].message == "'break' outside of a loop");
    CHECK(r.diagnostics[1].message == "'continue' outside of a loop");
}

TEST_CASE("break inside a function declared in a loop does not leave the loop") {
    const ms::ParseResult r = ms::parse("while true { fn f() { break; } }");
    REQUIRE(r.diagnostics.size() == 1);
    CHECK(r.diagnostics[0].message == "'break' outside of a loop");
}
