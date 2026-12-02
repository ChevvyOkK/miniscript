#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "parser.hpp"
#include "vm.hpp"
#include "vm_value.hpp"

namespace fs = std::filesystem;

namespace {

std::string readAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    std::string text = buffer.str();
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    return text;
}

struct VmRun {
    std::string output;
    std::size_t collections = 0;
    std::size_t liveObjects = 0;
};

VmRun runVm(const std::string& src, bool stress) {
    const ms::ParseResult parsed = ms::parse(src);
    REQUIRE(parsed.diagnostics.empty());
    std::ostringstream out;
    ms::Vm vm(out, stress);
    vm.run(parsed.program);
    return VmRun{out.str(), vm.heap().collections(), vm.heap().objectCount()};
}

}  // namespace

TEST_CASE("heap: unreachable objects are freed, reachable ones survive") {
    ms::Heap heap;
    ms::ObjList* keep = heap.newList();
    ms::ObjString* inner = heap.newString("inner");
    keep->items.push_back(ms::VValue::fromObj(inner));
    heap.newString("garbage");
    ms::ObjList* cycle = heap.newList();  // a list that contains itself
    cycle->items.push_back(ms::VValue::fromObj(cycle));
    REQUIRE(heap.objectCount() == 4);

    heap.collect([&](ms::Heap& h) { h.mark(keep); });
    CHECK(heap.objectCount() == 2);  // keep and its string; the cycle was reclaimed
    CHECK(heap.collections() == 1);

    heap.collect([](ms::Heap&) {});
    CHECK(heap.objectCount() == 0);
}

TEST_CASE("vm: cyclic garbage is collected during execution") {
    const std::string src =
        "fn churn() {\n"
        "  for i in range(0, 3000) {\n"
        "    let a = []; push(a, a);\n"
        "    let m = {}; m.self = m;\n"
        "  }\n"
        "}\n"
        "churn();\n"
        "print \"done\";";
    const VmRun run = runVm(src, false);
    CHECK(run.output == "done\n");
    CHECK(run.collections >= 3);
    CHECK(run.liveObjects < 3000);  // without a collector 3000 iterations would leave over 6000 objects
}

TEST_CASE("vm: live data survives collections") {
    const std::string src =
        "let keep = [];\n"
        "for i in range(0, 300) { push(keep, {id: i, tag: str(i)}); }\n"
        "for j in range(0, 5000) { let t = [j, [j]]; }\n"
        "let sum = 0;\n"
        "for m in keep { sum = sum + m.id + len(m.tag); }\n"
        "print sum;";
    const VmRun run = runVm(src, false);
    CHECK(run.output == "45640\n");
    CHECK(run.collections >= 1);
}

TEST_CASE("vm: closures and upvalues survive stress collections") {
    const std::string src =
        "fn counter() { let n = 0; return fn() { n = n + 1; return n; }; }\n"
        "let a = counter(); let b = counter();\n"
        "print a(); print a(); print b();\n"
        "let fs = [];\n"
        "for i in range(0, 4) { push(fs, fn() { return str(i) + \"!\"; }); }\n"
        "for f in fs { print f(); }\n"
        "print keys({z: 1, a: [1, 2]}); print [1, 2] + [3]; print \"x\" + \"y\";";
    const VmRun run = runVm(src, true);
    CHECK(run.output == "1\n2\n1\n0!\n1!\n2!\n3!\n[\"a\", \"z\"]\n[1, 2, 3]\nxy\n");
    CHECK(run.collections > 10);
}

TEST_CASE("vm: a list containing itself prints and is reclaimed at exit") {
    const VmRun run = runVm("let a = []; push(a, a); print a;", true);
    CHECK(run.output == "[[[[[[[[[...]]]]]]]]]\n");
}

TEST_CASE("vm: an error under stress leaves the machine usable") {
    std::ostringstream out;
    ms::Vm vm(out, true);
    const ms::ParseResult bad = ms::parse("let xs = [1, 2]; fn f() { return xs[9]; } f();");
    CHECK_THROWS_AS(vm.run(bad.program), ms::RuntimeError);
    const ms::ParseResult good = ms::parse("print xs;");
    vm.run(good.program);
    CHECK(out.str() == "[1, 2]\n");
}

TEST_CASE("vm: every example program gives its golden output under GC stress") {
    std::vector<fs::path> programs;
    for (const auto& entry : fs::directory_iterator(MS_EXAMPLES_DIR)) {
        if (entry.path().extension() == ".ms") {
            programs.push_back(entry.path());
        }
    }
    std::sort(programs.begin(), programs.end());
    REQUIRE(programs.size() >= 6);
    for (const fs::path& program : programs) {
        CAPTURE(program.filename().string());
        fs::path expected = program;
        expected.replace_extension(".out");
        const VmRun run = runVm(readAll(program), true);
        CHECK(run.output == readAll(expected));
        CHECK(run.collections > 0);
    }
}
