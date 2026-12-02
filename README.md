# MiniScript

Небольшой оригинальный язык программирования на C++20: лексер, парсер, tree-walking интерпретатор. Дальше по плану байткод, стековая VM и сборщик мусора. Это учебный проект, и цель в том, чтобы каждую строку можно было объяснить.

![CI](https://github.com/ChevvyOkK/miniscript/actions/workflows/ci.yml/badge.svg)

## Что это

Динамически типизированный язык с замыканиями, списками и словарями. Полное описание и грамматика в EBNF: [docs/language.md](docs/language.md).

## Тур по языку

```
// переменные, функции, рекурсия
fn fib(n) {
    if n < 2 { return n; }
    return fib(n - 1) + fib(n - 2);
}
print "fib(20) = " + str(fib(20));      // fib(20) = 6765

// замыкания держат переменные, а не значения
fn makeCounter() {
    let count = 0;
    return fn() { count = count + 1; return count; };
}
let a = makeCounter();
a();
print a();                              // 2

// списки, словари, цикл for
let m = { name: "miniscript", answer: 41 };
m.version = "0.3";
print keys(m);                          // ["answer", "name", "version"]
for k in keys(m) { print k; }
```

Больше примеров в [examples/](examples): `fib`, `closures`, `quicksort`, `primes`, `collections`. Каждый из них запускается в CI как golden-тест (вывод сравнивается с `.out`).

Ошибки показываются с позицией и подчёркиванием, синтаксические собираются все сразу:

```
error: expected expression, found ';'
 --> demo.ms:2:9
  |
2 | let y = ;
  |         ^
```

Ошибки времени выполнения печатают стек вызовов:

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

## Использование

```
miniscript file.ms          # выполнить файл
miniscript                  # REPL (одна инструкция на строку, `;` в конце можно опустить)
miniscript --ast file.ms    # напечатать синтаксическое дерево
miniscript --tokens file.ms # напечатать токены
```

Коды выхода: 0 успех, 65 синтаксическая ошибка, 70 ошибка времени выполнения, 66 файл не найден.

## Архитектура

```
исходный текст -> Lexer -> токены -> Parser -> AST -> Interpreter
                    |                  |                  |
                    +---- Diagnostic --+          RuntimeError + стек вызовов
```

| Файл | Роль |
| --- | --- |
| `src/lexer.*` | токены с позициями (строка, колонка в символах UTF-8); не бросает исключений, собирает все ошибки |
| `src/parser.*` | рекурсивный спуск для инструкций, Pratt для бинарных операторов, panic-mode восстановление |
| `src/ast.hpp` | AST на `std::variant` ([ADR 0001](docs/adr/0001-ast-representation.md)) |
| `src/diagnostic.*` | сообщения с фрагментом кода и `^^^` |
| `src/interpreter.*` | вычисление AST, окружения-замыкания, стек вызовов, лимит глубины 500 |
| `src/value.*`, `src/environment.hpp` | значения (`std::variant`), области видимости |
| `src/stdlib.*` | `len push keys str num clock range` |

Разбор вех для чтения кода: [docs/review-M1.md](docs/review-M1.md), [M2](docs/review-M2.md), [M3](docs/review-M3.md).

## Сборка

Нужны CMake 3.20+ и компилятор с C++20 (GCC 11+, Clang 14+, MSVC 2022).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --build-config Release --output-on-failure
```

Предупреждения компилятора считаются ошибками (`-DMS_WERROR=OFF` отключает). Сборка с AddressSanitizer и UBSan: `-DMS_SANITIZE=ON` (GCC/Clang). Юнит-тесты на doctest подтягиваются через FetchContent.

## Тесты

76 тест-кейсов, 330 проверок (doctest): лексер 17, парсер 26, интерпретатор 32, golden-прогон примеров 1 (внутри 5 программ). В CI матрица: Linux GCC, Linux Clang, Windows MSVC и отдельная сборка Linux с ASan + UBSan.

## Честное состояние

- Готово: лексер, парсер, интерпретатор, стандартная библиотека, CI. M4–M6 ещё не начаты.
- Разработка велась без локального компилятора C++: сборка и тесты проверялись только в GitHub Actions.
- Интерпретатор ходит по дереву и не быстрый: области видимости это хеш-таблицы по именам. Именно это сравнится с VM в M6.
- Память: значения считаются через `shared_ptr`. Замыкание, лежащее в захваченной им области, образует цикл и не освобождается до конца работы (глобальные циклы разбираются при выходе). Поэтому LeakSanitizer в CI выключен; ASan и UBSan на остальные ошибки включены. Это закроет сборщик мусора из M5.
- Нет `break`/`continue`, модулей, ввода-вывода из файлов, многострочного ввода в REPL, отрицательных индексов.
- Числа это `double`; строки байтовые.

## Roadmap

- [x] M1: лексер, диагностика, CLI, CI (gcc, clang, MSVC, ASan/UBSan)
- [x] M2: парсер (Pratt + рекурсивный спуск), AST, восстановление после ошибок
- [x] M3: tree-walking интерпретатор, стек вызовов, stdlib, golden-тесты
- [ ] M4: компилятор в байткод и стековая VM
- [ ] M5: mark-and-sweep GC
- [ ] M6: бенчмарки VM против tree-walker

Лицензия: MIT.
