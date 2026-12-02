#include <doctest/doctest.h>

#include <sstream>
#include <string>

#include "interpreter.hpp"
#include "parser.hpp"

namespace {

std::string run(const std::string& src) {
    const ms::ParseResult parsed = ms::parse(src);
    REQUIRE(parsed.diagnostics.empty());
    std::ostringstream out;
    ms::Interpreter interpreter(out);
    interpreter.run(parsed.program);
    return out.str();
}

ms::RuntimeError runError(const std::string& src) {
    const ms::ParseResult parsed = ms::parse(src);
    REQUIRE(parsed.diagnostics.empty());
    std::ostringstream out;
    ms::Interpreter interpreter(out);
    try {
        interpreter.run(parsed.program);
    } catch (const ms::RuntimeError& e) {
        return e;
    }
    FAIL("expected a runtime error");
    return ms::RuntimeError{};
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

}  // namespace

TEST_CASE("arithmetic and number formatting") {
    CHECK(run("print 1 + 2 * 3;") == "7\n");
    CHECK(run("print 7 % 4;") == "3\n");
    CHECK(run("print 10 / 4;") == "2.5\n");
    CHECK(run("print -(3);") == "-3\n");
    CHECK(run("print 0.1 + 0.2;") == "0.3\n");
    CHECK(run("print 2 * 3 - 4 / 2;") == "4\n");
}

TEST_CASE("strings and lists concatenate with +") {
    CHECK(run("print \"ab\" + \"cd\";") == "abcd\n");
    CHECK(run("print [1] + [2, 3];") == "[1, 2, 3]\n");
}

TEST_CASE("comparison and equality") {
    CHECK(run("print 1 < 2; print 2 <= 2; print 3 > 4; print \"a\" < \"b\";") == "true\ntrue\nfalse\ntrue\n");
    CHECK(run("print 1 == 1; print \"x\" != \"x\"; print nil == nil; print nil == false;") ==
          "true\nfalse\ntrue\nfalse\n");
}

TEST_CASE("only nil and false are falsy") {
    CHECK(run("print !nil; print !false; print !0; print !\"\";") == "true\ntrue\nfalse\nfalse\n");
}

TEST_CASE("and/or return an operand and short-circuit") {
    CHECK(run("print nil or \"x\"; print 1 and 2; print false and 2; print 1 or 2;") == "x\n2\nfalse\n1\n");
    CHECK(run("let n = 0; fn bump() { n = n + 1; return true; } false and bump(); true or bump(); print n;") ==
          "0\n");
}

TEST_CASE("lists and maps have reference semantics") {
    CHECK(run("let a = [1]; let b = a; push(b, 2); print a;") == "[1, 2]\n");
    CHECK(run("let a = [1]; print a == a; print [1] == [1];") == "true\nfalse\n");
    CHECK(run("let m = {}; let n = m; n.k = 1; print m.k;") == "1\n");
}

TEST_CASE("indexing and assignment into lists and maps") {
    CHECK(run("let xs = [1, 2, 3]; xs[1] = 20; print xs[1]; print xs;") == "20\n[1, 20, 3]\n");
    CHECK(run("let m = {a: 1}; m[\"b\"] = 2; print m;") == "{\"a\": 1, \"b\": 2}\n");
    CHECK(run("print \"hey\"[1];") == "e\n");
    CHECK(run("let m = {}; print m.nothing;") == "nil\n");
}

TEST_CASE("variables, blocks and shadowing") {
    CHECK(run("let x = 1; { let x = 2; print x; } print x;") == "2\n1\n");
    CHECK(run("let x = 1; { x = 5; } print x;") == "5\n");
    CHECK(run("let x; print x;") == "nil\n");
}

TEST_CASE("if, else if, else") {
    const std::string prog =
        "fn sign(n) { if n < 0 { return \"neg\"; } else if n == 0 { return \"zero\"; } else { return \"pos\"; } }"
        "print sign(-3); print sign(0); print sign(9);";
    CHECK(run(prog) == "neg\nzero\npos\n");
}

TEST_CASE("while and for loops") {
    CHECK(run("let i = 0; let s = 0; while i < 5 { s = s + i; i = i + 1; } print s;") == "10\n");
    CHECK(run("for x in [1, 2] { print x; }") == "1\n2\n");
    CHECK(run("for c in \"ab\" { print c; }") == "a\nb\n");
    CHECK(run("for k in {b: 1, a: 2} { print k; }") == "a\nb\n");
}

TEST_CASE("pushing to a list while iterating over it is safe") {
    CHECK(run("let xs = [1]; for x in xs { if len(xs) < 3 { push(xs, x + 1); } } print xs;") == "[1, 2, 3]\n");
}

TEST_CASE("return exits nested loops and blocks") {
    CHECK(run("fn f() { for i in range(0, 10) { while true { if i == 2 { return i; } i = i + 1; } } } print f();") ==
          "2\n");
}

TEST_CASE("functions without return give nil") {
    CHECK(run("fn f() { } print f();") == "nil\n");
    CHECK(run("fn f() { return; } print f();") == "nil\n");
}

TEST_CASE("recursion") {
    CHECK(run("fn fact(n) { if n <= 1 { return 1; } return n * fact(n - 1); } print fact(10);") == "3628800\n");
}

TEST_CASE("closures keep their own state") {
    const std::string prog =
        "fn counter() { let n = 0; return fn() { n = n + 1; return n; }; }"
        "let a = counter(); let b = counter();"
        "print a(); print a(); print b();";
    CHECK(run(prog) == "1\n2\n1\n");
}

TEST_CASE("each loop iteration gets a fresh variable") {
    const std::string prog = "let fs = []; for i in range(0, 3) { push(fs, fn() { return i; }); }"
                             "for f in fs { print f(); }";
    CHECK(run(prog) == "0\n1\n2\n");
}

TEST_CASE("functions are values") {
    CHECK(run("fn twice(f, x) { return f(f(x)); } print twice(fn(n) { return n * 3; }, 2);") == "18\n");
    CHECK(run("fn f() { } print f;") == "<fn f>\n");
    CHECK(run("print len;") == "<native len>\n");
}

TEST_CASE("standard library") {
    CHECK(run("print len(\"abc\"); print len([1, 2]); print len({a: 1});") == "3\n2\n1\n");
    CHECK(run("let xs = []; push(xs, 1); push(xs, \"a\"); print xs;") == "[1, \"a\"]\n");
    CHECK(run("print keys({b: 1, a: 2});") == "[\"a\", \"b\"]\n");
    CHECK(run("print str(1.5) + str(true) + str(nil);") == "1.5truenil\n");
    CHECK(run("print num(\"2.5\") + 1; print num(\"abc\"); print num(\" 1\"); print num(7);") == "3.5\nnil\nnil\n7\n");
    CHECK(run("print range(2, 5); print range(3, 3);") == "[2, 3, 4]\n[]\n");
    CHECK(run("print clock() >= 0;") == "true\n");
}

TEST_CASE("run returns the value of a trailing expression statement") {
    const ms::ParseResult parsed = ms::parse("let x = 2; x * 21;");
    REQUIRE(parsed.diagnostics.empty());
    std::ostringstream out;
    ms::Interpreter interpreter(out);
    const auto value = interpreter.run(parsed.program);
    REQUIRE(value.has_value());
    CHECK(std::get<double>(*value) == doctest::Approx(42.0));
}

TEST_CASE("globals persist between run calls (REPL)") {
    std::ostringstream out;
    ms::Interpreter interpreter(out);
    const ms::ParseResult first = ms::parse("let x = 5; fn f() { return x; }");
    const ms::ParseResult second = ms::parse("print f() + 1;");
    interpreter.run(first.program);
    interpreter.run(second.program);
    CHECK(out.str() == "6\n");
}

TEST_CASE("undefined variable reports its position") {
    const ms::RuntimeError e = runError("let a = 1;\nprint b;");
    CHECK(e.message == "undefined variable 'b'");
    CHECK(e.span.line == 2);
    CHECK(e.span.column == 7);
}

TEST_CASE("assigning to an undefined variable is an error") {
    const ms::RuntimeError e = runError("x = 1;");
    CHECK(contains(e.message, "undefined variable 'x'"));
}

TEST_CASE("type errors name the operator and both operand types") {
    CHECK(runError("print 1 + \"a\";").message ==
          "operands of '+' must be two numbers, two strings or two lists, got number and string");
    CHECK(runError("print \"a\" - 1;").message == "operands of '-' must be numbers, got string and number");
    CHECK(runError("print 1 < \"a\";").message == "operands of '<' must be two numbers or two strings, got number and string");
    CHECK(runError("print -\"a\";").message == "operand of unary '-' must be a number, got string");
}

TEST_CASE("division and modulo by zero") {
    CHECK(runError("print 1 / 0;").message == "division by zero");
    CHECK(runError("print 1 % 0;").message == "modulo by zero");
}

TEST_CASE("calling a non-function or with the wrong arity") {
    CHECK(runError("let x = 1; x();").message == "can only call functions, not number");
    CHECK(runError("fn f(a, b) { } f(1);").message == "function 'f' expects 2 argument(s) but got 1");
    CHECK(runError("len();").message == "len() expects 1 argument(s) but got 0");
}

TEST_CASE("bad indexes") {
    CHECK(runError("let xs = [1]; print xs[5];").message == "list index out of range: 5 (length 1)");
    CHECK(runError("let xs = [1]; print xs[-1];").message == "list index out of range: -1 (length 1)");
    CHECK(runError("let xs = [1]; print xs[0.5];").message == "list index must be an integer, got 0.5");
    CHECK(runError("let m = {}; print m[1];").message == "map keys must be strings, got number");
    CHECK(runError("let s = \"a\"; s[0] = \"b\";").message == "strings are immutable");
    CHECK(runError("print 5[0];").message == "cannot index a value of type number");
}

TEST_CASE("native function errors are reported at the call") {
    const ms::RuntimeError e = runError("push(1, 2);");
    CHECK(e.message == "push() expects a list as its first argument, got number");
    CHECK(e.span.column == 1);
    CHECK(runError("for x in 5 { }").message == "cannot iterate over a value of type number");
}

TEST_CASE("stack trace lists every active call, outermost first") {
    const ms::RuntimeError e = runError("fn inner() { return 1 / 0; }\nfn outer() { return inner(); }\nouter();");
    REQUIRE(e.trace.size() == 3);
    CHECK(e.trace[0].function == "<script>");
    CHECK(e.trace[0].location.line == 3);
    CHECK(e.trace[1].function == "outer");
    CHECK(e.trace[1].location.line == 2);
    CHECK(e.trace[2].function == "inner");
    CHECK(e.trace[2].location.line == 1);
}

TEST_CASE("infinite recursion is stopped by the call depth limit") {
    const ms::RuntimeError e = runError("fn f() { return f(); } f();");
    CHECK(contains(e.message, "maximum call depth exceeded"));
    CHECK(e.trace.size() > 100);
}

TEST_CASE("an error inside a function does not corrupt the next run") {
    std::ostringstream out;
    ms::Interpreter interpreter(out);
    const ms::ParseResult bad = ms::parse("fn f() { return 1 / 0; } f();");
    CHECK_THROWS_AS(interpreter.run(bad.program), ms::RuntimeError);
    const ms::ParseResult good = ms::parse("print 1;");
    interpreter.run(good.program);
    CHECK(out.str() == "1\n");
}

TEST_CASE("runtime error rendering has a snippet and a stack trace") {
    const std::string src = "fn f() {\n  return 1 / 0;\n}\nf();";
    const ms::RuntimeError e = runError(src);
    const std::string expected =
        "runtime error: division by zero\n"
        " --> t.ms:2:10\n"
        "  |\n"
        "2 |   return 1 / 0;\n"
        "  | " + std::string(9, ' ') + "^^^^^\n"
        "stack trace (most recent call last):\n"
        "  at <script> (t.ms:4:1)\n"
        "  at f (t.ms:2:10)\n";
    CHECK(ms::renderRuntimeError(e, src, "t.ms") == expected);
}

TEST_CASE("printing deeply nested or self-containing lists terminates") {
    // The cycle is cut at the end of the program: the tree-walker uses reference counting
    // and cannot reclaim a list that contains itself.
    CHECK(run("let a = []; push(a, a); print a; a[0] = nil;") == "[[[[[[[[[...]]]]]]]]]\n");
}

TEST_CASE("break and continue in while and for loops") {
    CHECK(run("let i = 0; while true { i = i + 1; if i > 3 { break; } if i == 2 { continue; } print i; }") == "1\n3\n");
    CHECK(run("for x in range(0, 5) { if x == 1 { continue; } if x == 3 { break; } print x; }") == "0\n2\n");
}
