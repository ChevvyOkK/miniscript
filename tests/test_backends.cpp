#include <doctest/doctest.h>

#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "compiler.hpp"
#include "engine.hpp"
#include "interpreter.hpp"
#include "parser.hpp"
#include "vm.hpp"

// Every case here runs through BOTH backends and must give identical results.

namespace {

using ms::Backend;

const Backend kBackends[] = {Backend::Tree, Backend::Vm};

const char* name(Backend b) {
    return b == Backend::Tree ? "tree" : "vm";
}

std::string run(Backend backend, const std::string& src) {
    const ms::ParseResult parsed = ms::parse(src);
    REQUIRE(parsed.diagnostics.empty());
    std::ostringstream out;
    const auto engine = ms::makeEngine(backend, out);
    engine->run(parsed.program);
    return out.str();
}

ms::RuntimeError runError(Backend backend, const std::string& src) {
    const ms::ParseResult parsed = ms::parse(src);
    REQUIRE(parsed.diagnostics.empty());
    std::ostringstream out;
    const auto engine = ms::makeEngine(backend, out);
    try {
        engine->run(parsed.program);
    } catch (const ms::RuntimeError& e) {
        return e;
    }
    FAIL("expected a runtime error");
    return ms::RuntimeError{};
}

}  // namespace

TEST_CASE("programs print the same output on both backends") {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"print 1 + 2 * 3; print 7 % 4; print 10 / 4; print -(3); print 0.1 + 0.2;", "7\n3\n2.5\n-3\n0.3\n"},
        {"print \"ab\" + \"cd\"; print [1] + [2, 3];", "abcd\n[1, 2, 3]\n"},
        {"print 1 < 2; print 2 <= 2; print 3 > 4; print \"a\" < \"b\"; print nil == false;",
         "true\ntrue\nfalse\ntrue\nfalse\n"},
        {"print !nil; print !false; print !0; print !\"\";", "true\ntrue\nfalse\nfalse\n"},
        {"print nil or \"x\"; print 1 and 2; print false and 2; print 1 or 2;", "x\n2\nfalse\n1\n"},
        {"let n = 0; fn bump() { n = n + 1; return true; } false and bump(); true or bump(); print n;", "0\n"},
        {"let a = [1]; let b = a; push(b, 2); print a; print a == a; print [1] == [1];", "[1, 2]\ntrue\nfalse\n"},
        {"let xs = [1, 2, 3]; xs[1] = 20; print xs; let m = {a: 1}; m[\"b\"] = 2; print m; print m.zz;",
         "[1, 20, 3]\n{\"a\": 1, \"b\": 2}\nnil\n"},
        {"print \"hey\"[1];", "e\n"},
        {"let x = 1; { let x = 2; print x; } print x; { x = 5; } print x; let y; print y;", "2\n1\n5\nnil\n"},
        {"fn sign(n) { if n < 0 { return \"neg\"; } else if n == 0 { return \"zero\"; } else { return \"pos\"; } }"
         "print sign(-3); print sign(0); print sign(9);",
         "neg\nzero\npos\n"},
        {"let i = 0; let s = 0; while i < 5 { s = s + i; i = i + 1; } print s;", "10\n"},
        {"for x in [1, 2] { print x; } for c in \"ab\" { print c; } for k in {b: 1, a: 2} { print k; }",
         "1\n2\na\nb\na\nb\n"},
        {"let xs = [1]; for x in xs { if len(xs) < 3 { push(xs, x + 1); } } print xs;", "[1, 2, 3]\n"},
        {"fn f() { for i in range(0, 10) { while true { if i == 2 { return i; } i = i + 1; } } } print f();", "2\n"},
        {"fn f() { } print f(); fn g() { return; } print g();", "nil\nnil\n"},
        {"fn fact(n) { if n <= 1 { return 1; } return n * fact(n - 1); } print fact(10);", "3628800\n"},
        {"fn counter() { let n = 0; return fn() { n = n + 1; return n; }; }"
         "let a = counter(); let b = counter(); print a(); print a(); print b();",
         "1\n2\n1\n"},
        {"let fs = []; for i in range(0, 3) { push(fs, fn() { return i; }); } for f in fs { print f(); }",
         "0\n1\n2\n"},
        {"fn twice(f, x) { return f(f(x)); } print twice(fn(n) { return n * 3; }, 2); fn g() { } print g; print len;",
         "18\n<fn g>\n<native len>\n"},
        {"print len(\"abc\"); print len([1, 2]); print len({a: 1}); print keys({b: 1, a: 2}); print str(1.5) + str(true);",
         "3\n2\n1\n[\"a\", \"b\"]\n1.5true\n"},
        {"print num(\"2.5\") + 1; print num(\"abc\"); print num(\" 1\"); print range(2, 5); print range(3, 3);",
         "3.5\nnil\nnil\n[2, 3, 4]\n[]\n"},
        // upvalues shared between sibling closures, and nested capture through two levels
        {"fn make() { let n = 0; let inc = fn() { n = n + 1; }; let get = fn() { return n; }; inc(); inc(); return get; }"
         "print make()();",
         "2\n"},
        {"fn outer() { let x = 1; fn mid() { fn inner() { x = x + 10; return x; } return inner; } return mid(); }"
         "let f = outer(); print f(); print f();",
         "11\n21\n"},
        {"fn f() { let a = 1; { let b = 2; fn g() { return a + b; } return g; } } print f()();", "3\n"},
        // break / continue, including closing captured variables
        {"let i = 0; while true { i = i + 1; if i % 2 == 0 { continue; } if i > 7 { break; } print i; }", "1\n3\n5\n7\n"},
        {"for x in range(0, 10) { if x == 3 { continue; } if x == 6 { break; } print x; }", "0\n1\n2\n4\n5\n"},
        {"let s = []; for n in range(0, 5) { push(s, fn() { return n; }); if n == 2 { break; } } for f in s { print f(); }",
         "0\n1\n2\n"},
        {"for a in [1, 2] { for b in [1, 2, 3] { if b == 2 { break; } print a * 10 + b; } }", "11\n21\n"},
        {"let r = []; for a in [1, 2, 3] { let t = a * 2; if a == 2 { continue; } push(r, t); } print r;", "[2, 6]\n"},
    };
    for (const Backend backend : kBackends) {
        for (const auto& c : cases) {
            CAPTURE(name(backend));
            CAPTURE(c.first);
            CHECK(run(backend, c.first) == c.second);
        }
    }
}

TEST_CASE("runtime errors have the same message and position on both backends") {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"print b;", "undefined variable 'b'"},
        {"x = 1;", "assignment to undefined variable 'x'"},
        {"print 1 + \"a\";", "operands of '+' must be two numbers, two strings or two lists, got number and string"},
        {"print \"a\" - 1;", "operands of '-' must be numbers, got string and number"},
        {"print 1 < \"a\";", "operands of '<' must be two numbers or two strings, got number and string"},
        {"print -\"a\";", "operand of unary '-' must be a number, got string"},
        {"print 1 / 0;", "division by zero"},
        {"print 1 % 0;", "modulo by zero"},
        {"let x = 1; x();", "can only call functions, not number"},
        {"fn f(a, b) { } f(1);", "function 'f' expects 2 argument(s) but got 1"},
        {"len();", "len() expects 1 argument(s) but got 0"},
        {"let xs = [1]; print xs[5];", "list index out of range: 5 (length 1)"},
        {"let xs = [1]; print xs[-1];", "list index out of range: -1 (length 1)"},
        {"let xs = [1]; print xs[0.5];", "list index must be an integer, got 0.5"},
        {"let m = {}; print m[1];", "map keys must be strings, got number"},
        {"let s = \"a\"; s[0] = \"b\";", "strings are immutable"},
        {"print 5[0];", "cannot index a value of type number"},
        {"push(1, 2);", "push() expects a list as its first argument, got number"},
        {"for x in 5 { }", "cannot iterate over a value of type number"},
        {"fn f() { return f(); } f();", "maximum call depth exceeded (500)"},
    };
    for (const Backend backend : kBackends) {
        for (const auto& c : cases) {
            CAPTURE(name(backend));
            CAPTURE(c.first);
            CHECK(runError(backend, c.first).message == c.second);
        }
    }
}

TEST_CASE("error spans and stack traces agree between backends") {
    const std::string src = "fn inner() { return 1 / 0; }\nfn outer() { return inner(); }\nouter();";
    const ms::RuntimeError tree = runError(Backend::Tree, src);
    const ms::RuntimeError vm = runError(Backend::Vm, src);
    CHECK(vm.span.line == tree.span.line);
    CHECK(vm.span.column == tree.span.column);
    REQUIRE(vm.trace.size() == 3);
    REQUIRE(tree.trace.size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(vm.trace[i].function == tree.trace[i].function);
        CHECK(vm.trace[i].location.line == tree.trace[i].location.line);
        CHECK(vm.trace[i].location.column == tree.trace[i].location.column);
    }
    CHECK(vm.trace[1].function == "outer");
}

TEST_CASE("rendered runtime error is identical on both backends") {
    const std::string src = "fn f() {\n  return 1 / 0;\n}\nf();";
    CHECK(ms::renderRuntimeError(runError(Backend::Vm, src), src, "t.ms") ==
          ms::renderRuntimeError(runError(Backend::Tree, src), src, "t.ms"));
}

TEST_CASE("globals persist across runs on both backends (REPL)") {
    for (const Backend backend : kBackends) {
        CAPTURE(name(backend));
        std::ostringstream out;
        const auto engine = ms::makeEngine(backend, out);
        const ms::ParseResult first = ms::parse("let x = 5; fn f() { return x; }");
        const ms::ParseResult second = ms::parse("f() + 1;");
        engine->run(first.program);
        const auto shown = engine->run(second.program);
        REQUIRE(shown.has_value());
        CHECK(*shown == "6");
    }
}

TEST_CASE("the vm recovers after a runtime error") {
    std::ostringstream out;
    ms::Vm vm(out);
    const ms::ParseResult bad = ms::parse("fn f() { let n = 1; return fn() { return n / 0; }; } let g = f(); g();");
    CHECK_THROWS_AS(vm.run(bad.program), ms::RuntimeError);
    const ms::ParseResult good = ms::parse("print 1;");
    vm.run(good.program);
    CHECK(out.str() == "1\n");
}

TEST_CASE("disassembler lists functions, constants and jumps") {
    const ms::ParseResult parsed = ms::parse("fn add(a, b) { return a + b; }\nif true { print add(1, 2); }");
    REQUIRE(parsed.diagnostics.empty());
    ms::Heap heap;
    const std::string listing = ms::disassemble(*ms::compileProgram(parsed.program, heap));
    CHECK(listing.find("== <script>") != std::string::npos);
    CHECK(listing.find("== add (arity 2") != std::string::npos);
    CHECK(listing.find("CLOSURE") != std::string::npos);
    CHECK(listing.find("ADD") != std::string::npos);
    CHECK(listing.find("JUMP_IF_FALSE ->") != std::string::npos);
    CHECK(listing.find("CALL 2") != std::string::npos);
}
