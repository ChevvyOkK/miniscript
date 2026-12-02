// Benchmarks: the same MiniScript programs on the tree-walker and on the bytecode VM.
// Prints a Markdown table. Usage: miniscript_bench [repetitions]   (default 3, best time is reported)

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "engine.hpp"
#include "interpreter.hpp"
#include "parser.hpp"

namespace {

struct Benchmark {
    const char* name;
    const char* source;
};

const Benchmark kBenchmarks[] = {
    {"fib(30), recursive calls",
     "fn fib(n) { if n < 2 { return n; } return fib(n - 1) + fib(n - 2); }\n"
     "print fib(30);\n"},
    {"loop sum, 3M iterations",
     "fn run() { let s = 0; let i = 0; while i < 3000000 { s = s + i; i = i + 1; } return s; }\n"
     "print run();\n"},
    {"string concat, 20k appends",
     "fn run() { let s = \"\"; for i in range(0, 20000) { s = s + \"x\"; } return len(s); }\n"
     "print run();\n"},
    {"closure calls, 1M",
     "fn make() { let n = 0; return fn() { n = n + 1; return n; }; }\n"
     "fn run() { let c = make(); let i = 0; while i < 1000000 { c(); i = i + 1; } return c(); }\n"
     "print run();\n"},
    {"quicksort, 20k numbers",
     "fn quicksort(xs) {\n"
     "  if len(xs) < 2 { return xs; }\n"
     "  let pivot = xs[0]; let less = []; let more = []; let i = 1;\n"
     "  while i < len(xs) { if xs[i] < pivot { push(less, xs[i]); } else { push(more, xs[i]); } i = i + 1; }\n"
     "  return quicksort(less) + [pivot] + quicksort(more);\n"
     "}\n"
     "fn run() {\n"
     "  let xs = []; let x = 12345; let i = 0;\n"
     "  while i < 20000 { x = (x * 1664525 + 1013904223) % 4294967296; push(xs, x); i = i + 1; }\n"
     "  let sorted = quicksort(xs);\n"
     "  let ok = true; i = 1;\n"
     "  while i < len(sorted) { if sorted[i - 1] > sorted[i] { ok = false; } i = i + 1; }\n"
     "  return str(ok) + \" \" + str(sorted[0]) + \" \" + str(sorted[len(sorted) - 1]);\n"
     "}\n"
     "print run();\n"},
};

struct Result {
    double bestMs = 0.0;
    std::string output;
};

Result measure(ms::Backend backend, const ms::Program& program, int repetitions) {
    Result result;
    result.bestMs = 1e300;
    for (int rep = 0; rep < repetitions; ++rep) {
        std::ostringstream out;
        const auto engine = ms::makeEngine(backend, out);
        const auto start = std::chrono::steady_clock::now();
        engine->run(program);
        const auto stop = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(stop - start).count();
        result.bestMs = std::min(result.bestMs, ms);
        result.output = out.str();
    }
    return result;
}

std::string cpuModel() {
    std::ifstream in("/proc/cpuinfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("model name", 0) == 0) {
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos && colon + 2 <= line.size()) {
                return line.substr(colon + 2);
            }
        }
    }
    return "unknown (no /proc/cpuinfo)";
}

std::string compilerName() {
#if defined(__clang__)
    return std::string("clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("gcc ") + __VERSION__;
#elif defined(_MSC_VER)
    return "msvc " + std::to_string(_MSC_VER);
#else
    return "unknown";
#endif
}

}  // namespace

int main(int argc, char** argv) {
    const int repetitions = argc > 1 ? std::max(1, std::atoi(argv[1])) : 3;
    std::cout << "CPU: " << cpuModel() << "\n";
    std::cout << "Compiler: " << compilerName() << "\n";
    std::cout << "Repetitions per cell: " << repetitions << " (best time reported)\n\n";
    std::cout << "| Benchmark | Tree-walker, ms | Bytecode VM, ms | Speedup | Output |\n";
    std::cout << "| --- | ---: | ---: | ---: | --- |\n";

    bool failed = false;
    for (const Benchmark& b : kBenchmarks) {
        const ms::ParseResult parsed = ms::parse(b.source);
        if (!parsed.diagnostics.empty()) {
            std::cerr << "benchmark does not parse: " << b.name << "\n";
            return 2;
        }
        const Result tree = measure(ms::Backend::Tree, parsed.program, repetitions);
        const Result vm = measure(ms::Backend::Vm, parsed.program, repetitions);
        std::string output = vm.output;
        while (!output.empty() && output.back() == '\n') {
            output.pop_back();
        }
        const bool same = tree.output == vm.output;
        failed = failed || !same;
        char row[256];
        std::snprintf(row, sizeof row, "| %s | %.0f | %.0f | %.1fx | %s%s |\n", b.name, tree.bestMs, vm.bestMs,
                      tree.bestMs / vm.bestMs, output.c_str(), same ? "" : " MISMATCH");
        std::cout << row;
    }
    return failed ? 1 : 0;
}
