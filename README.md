English · [Русский](README.ru.md)

# MiniScript

A small original programming language in C++20 with two executors: a tree-walking interpreter and a bytecode compiler with a stack-based virtual machine and its own garbage collector. This is a learning project; the goal is that every line can be explained in an interview.

![CI](https://github.com/ChevvyOkK/miniscript/actions/workflows/ci.yml/badge.svg)

The documents under `docs/` (language description, bytecode, ADRs, milestone reviews, interview notes) are written in Russian.

## What it is

A dynamically typed language with closures, lists, dictionaries, `break` and `continue`. Full description and the EBNF grammar: [docs/language.md](docs/language.md) (in Russian). The bytecode is described in [docs/bytecode.md](docs/bytecode.md) (in Russian).

## Language tour

```
// variables, functions, recursion
fn fib(n) {
    if n < 2 { return n; }
    return fib(n - 1) + fib(n - 2);
}
print "fib(20) = " + str(fib(20));      // fib(20) = 6765

// closures capture variables, not values
fn makeCounter() {
    let count = 0;
    return fn() { count = count + 1; return count; };
}
let a = makeCounter();
a();
print a();                              // 2

// lists, dictionaries, loops, break and continue
let m = { name: "miniscript", answer: 41 };
m.version = "0.3";
for k in keys(m) {
    if k == "name" { continue; }
    print k;                            // answer, version
}
```

More examples in [examples/](examples): `fib`, `closures`, `quicksort`, `primes`, `collections`, `loops`. Each one runs in CI on both backends and is compared with its `.out` file.

Syntax errors are collected all at once, with underlining:

```
error: expected expression, found ';'
 --> demo.ms:2:9
  |
2 | let y = ;
  |         ^
```

Runtime errors print a call stack (the same on both backends):

```
runtime error: division by zero
 --> t.ms:2:10
  |
2 |   return 1 / 0;
  |          ^^^^^
stack trace (most recent call last):
  at <script> (t.ms:4:1)
  at f (t.ms:2:10)
```

## Usage

After building with `cmake --build build --config Release`, the command
`cpack --config build/CPackConfig.cmake -C Release -G ZIP -B dist` creates an archive with the CLI and the examples.
Windows and Linux get such archives as CI artifacts. From the root of the unpacked archive:

```bash
./bin/miniscript examples/closures.ms
./bin/miniscript --backend=tree examples/closures.ms
./bin/miniscript --dis examples/closures.ms
```

On Windows use `./bin/miniscript.exe`. The first two commands must produce the same output;
the reference is in `examples/closures.out`. The third command shows the VM instructions.

```
miniscript file.ms                # run (the vm backend is the default)
miniscript --backend=tree file.ms # run with the tree-walker
miniscript --dis file.ms          # show the bytecode
miniscript --ast file.ms          # syntax tree
miniscript --tokens file.ms       # tokens
miniscript --gc-stress file.ms    # the VM collects garbage after every allocation
miniscript                        # REPL (one statement per line, the trailing `;` can be omitted)
```

Exit codes: 0 success, 65 syntax error, 70 runtime error, 66 file not found.

## Architecture

```
                 source text
                       |
                     Lexer ---------------------------+
                       |                              |
                  tokens (Span)                       |
                       |                              v
                     Parser ---------------------> Diagnostic
                       |                       (position, ^^^, help)
                      AST  (std::variant)
                       |
          +------------+---------------+
          |                            |
     Interpreter                   Compiler
   (tree-walker,                       |
 shared_ptr values)               bytecode (Chunk)
          |                            |
          |                       VM (stack, frames, upvalues)
          |                            |
          |                       Heap + mark-and-sweep GC
          +------------+---------------+
                       |
        RuntimeError + call stack (shared format)
```

| File                                                      | Role                                                                                                |
| --------------------------------------------------------- | --------------------------------------------------------------------------------------------------- |
| `src/lexer.*`                                             | tokens with positions (line and column in UTF-8 characters); throws no exceptions, collects all errors |
| `src/parser.*`                                            | recursive descent for statements, Pratt for binary operators, panic-mode recovery                   |
| `src/ast.hpp`                                             | AST on `std::variant` ([ADR 0001](docs/adr/0001-ast-representation.md))                             |
| `src/interpreter.*`, `src/value.*`, `src/environment.hpp` | tree-walker: values on `std::variant`, scopes                                                       |
| `src/compiler.*`, `src/bytecode.hpp`                      | AST to bytecode; locals, upvalues, loops, `break`/`continue`                                        |
| `src/vm.*`, `src/vm_value.*`                              | stack VM, heap objects, garbage collector                                                           |
| `src/engine.*`                                            | one interface over the two backends                                                                 |
| `src/stdlib.*` and natives in `vm.cpp`                    | `len push keys str num clock range` (twice: one set per backend)                                    |
| `bench/`                                                  | benchmarks: tree-walker against VM                                                                  |

Per-milestone walkthroughs for reading the code (in Russian): [M1](docs/review-M1.md), [M2](docs/review-M2.md), [M3](docs/review-M3.md), [M4](docs/review-M4.md), [M5](docs/review-M5.md), [M6](docs/review-M6.md). Interview questions: [docs/interview-notes.md](docs/interview-notes.md) (in Russian).

## Build

You need CMake 3.20+ and a C++20 compiler (GCC 11+, Clang 14+, MSVC 2022).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --build-config Release --output-on-failure
./build/bench/miniscript_bench 3     # benchmarks
```

Compiler warnings are treated as errors (`-DMS_WERROR=OFF` turns this off). A build with AddressSanitizer and UBSan: `-DMS_SANITIZE=ON` (GCC/Clang). The doctest unit tests are fetched through FetchContent.

## Tests

94 test cases, 621 assertions (doctest): lexer 17, parser 29, interpreter 33, golden run of the examples 1 (6 programs on two backends), backend comparison 7, garbage collector 7. Everything runs in CI:

- Linux GCC, Linux Clang, Windows MSVC (Release, warnings as errors);
- Linux Clang with AddressSanitizer + UBSan + **LeakSanitizer**, plus all examples under `--gc-stress`;
- a separate job with the benchmarks.

### Parser fuzzing

The build needs Clang with libFuzzer, ASan and UBSan. CI starts from the language examples and runs 20,000 inputs.

```bash
cmake -S . -B fuzz-build -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=RelWithDebInfo -DMS_FUZZ_PARSER=ON
cmake --build fuzz-build --target miniscript_parser_fuzz --parallel
mkdir -p fuzz-results/corpus
cp examples/*.ms fuzz-results/corpus/
./fuzz-build/miniscript_parser_fuzz -seed=4529 -max_len=4096 -timeout=5 -runs=20000 -artifact_prefix=fuzz-results/ fuzz-results/corpus
```

The run checks the bounds and order of diagnostics, their formatting, and a walk over a successfully parsed AST.
A saved input can be passed to the program instead of the corpus directory. Executing MiniScript is not part of this run.
On Windows x64, LLVM-MinGW with libFuzzer included will work. When configuring, point to its `clang++.exe`,
add this toolchain's `bin` to `PATH` and run `miniscript_parser_fuzz.exe`.

## Benchmarks

Tree-walker against the bytecode VM, the same programs, best of 3 runs, Release build. Run on a GitHub-hosted runner `ubuntu-latest` (4 vCPUs, 16 GB; the CPU in this run was AMD EPYC 7763; gcc 15.2.0; GitHub runner hardware changes from run to run, so look at the ratio, not at the milliseconds). Program sources: [bench/bench.cpp](bench/bench.cpp). The output of both backends is compared, and the benchmark fails on a mismatch.

| Benchmark                              | Tree-walker, ms | Bytecode VM, ms | Speedup |
| -------------------------------------- | --------------: | --------------: | ------: |
| fib(30), recursive calls               |             644 |             149 |    4.3x |
| sum loop, 3M iterations                |             409 |             162 |    2.5x |
| string concatenation, 20k appends      |              14 |              16 |    0.9x |
| closure calls, 1M                      |             236 |              74 |    3.2x |
| quicksort, 20k numbers                 |             192 |              71 |    2.7x |

The VM is 2.5-4.3 times faster on calls and loops. There is no gain on string concatenation: both backends copy strings, and the VM adds a heap object allocation and garbage collector work. This is a known weak spot of the VM (no string interning, no ropes).

## Engineering Decisions

- **Variant instead of a class hierarchy for the AST and values** ([ADR 0001](docs/adr/0001-ast-representation.md), in Russian): the set of nodes is closed, and `std::visit` checks completeness at compile time.
- **Pratt for expressions, recursive descent for statements, panic-mode recovery:** one pass shows all independent syntax errors.
- **One error format for two backends.** The bytecode stores a `Span` for every byte, and the VM call stack is built from instruction positions. Tests compare the messages, positions and traces of the two backends.
- **Two implementations of values.** The tree uses `shared_ptr`, the VM uses its own heap. This gave a fair comparison and a proper place for the GC; the cost: the standard library is written twice.
- **Upvalues in the clox style:** an open upvalue points to a stack slot, and on exit the value moves inside. Closures that captured one variable share one upvalue; each `for` iteration gets a fresh variable.
- **Garbage collection only at safe points** (between instructions): native functions do not need to register temporary objects. The `--gc-stress` mode checks that the roots are complete.
- **Tests that compare, not only check:** golden output of the examples on two backends, identical errors on two backends.
- **Development without a local compiler.** The build and the tests were checked only in GitHub Actions; CI on three compilers with `-Werror` and sanitizers replaced the local loop.

## Known Limitations

- No modules, file I/O, labeled `break`, negative indexes, or multi-line input in the REPL.
- Numbers are `double`; strings are byte strings (indexing is by byte, not by Unicode character).
- The call limit is 500 on both backends; up to 256 local variables and 256 captured variables per function, up to 65,536 constants.
- The tree-walker uses reference counting: a list or dictionary that contains itself is not freed until the process ends (it breaks "closure and scope" cycles when the interpreter shuts down). In the VM the GC collects such cycles.
- The GC stops execution while it collects, pauses are not measured, and the threshold is by object count, not by bytes.
- Strings are not interned and have no rope representation: concatenation in a loop is quadratic.
- The VM is not optimized: no superinstructions, and globals are looked up in a hash table by name.
- The standard library is small: `len push keys str num clock range`.

## Roadmap

- [x] M1: lexer, diagnostics, CLI, CI (gcc, clang, MSVC, ASan/UBSan)
- [x] M2: parser (Pratt + recursive descent), AST, error recovery
- [x] M3: tree-walking interpreter, call stack, stdlib, golden tests
- [x] M4: bytecode compiler, stack VM, upvalues, `break`/`continue`, disassembler
- [x] M5: mark-and-sweep GC, stress mode, LeakSanitizer in CI
- [x] M6: benchmarks, final documentation

License: MIT.
