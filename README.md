# MiniScript

Небольшой оригинальный язык программирования на C++20: лексер, парсер, интерпретатор. Учебно-портфолио проект: цель в том, чтобы каждая строка была объяснима на собеседовании.

![CI](https://github.com/ChevvyOkK/miniscript/actions/workflows/ci.yml/badge.svg)

## Что это

Динамически типизированный язык с замыканиями, списками и словарями. Полное описание и грамматика в EBNF: [docs/language.md](docs/language.md).

```
fn counter() {
    let n = 0;
    return fn() { n = n + 1; return n; };
}
let c = counter();
c();
print c();   // 2
```

## Архитектура

```
исходный текст -> Lexer -> токены -> Parser -> AST -> Interpreter
                    |                  |
                    +--- Diagnostic ---+   (позиции, подчёркивание кареткой)
```

План дальше (M4–M6): компилятор в байткод и стековая VM, mark-and-sweep сборщик мусора, бенчмарки VM против tree-walker.

## Сборка

Нужны CMake 3.20+ и компилятор с C++20 (GCC 11+, Clang 14+, MSVC 2022).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --build-config Release --output-on-failure
```

Предупреждения компилятора считаются ошибками (`-DMS_WERROR=OFF` отключает). Сборка с AddressSanitizer и UBSan: `-DMS_SANITIZE=ON` (GCC/Clang). Юнит-тесты используют doctest, он подтягивается через FetchContent.

## Состояние

M1 и M2 завершены: лексер, парсер с восстановлением после ошибок, AST, диагностика с подчёркиванием. `miniscript file.ms` пока печатает AST (`--tokens` печатает токены); интерпретатор появится в M3. Тесты: 43 тест-кейса, 162 проверки (doctest), CI зелёный на gcc, clang, MSVC и под ASan/UBSan.

## Roadmap

- [x] M1: лексер, диагностика, CLI, CI (gcc, clang, MSVC, ASan/UBSan)
- [x] M2: парсер (Pratt + рекурсивный спуск), AST, восстановление после ошибок
- [ ] M3: tree-walking интерпретатор, стек вызовов, stdlib, golden-тесты
- [ ] M4: компилятор в байткод и стековая VM
- [ ] M5: mark-and-sweep GC
- [ ] M6: бенчмарки VM против tree-walker

Лицензия: MIT.
