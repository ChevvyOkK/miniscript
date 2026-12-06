[English](README.md) · Русский

# MiniScript

Небольшой оригинальный язык программирования на C++20 с двумя исполнителями: tree-walking интерпретатором и компилятором в байткод со стековой виртуальной машиной и собственным сборщиком мусора. Учебный проект: цель в том, чтобы каждую строку можно было объяснить на собеседовании.

![CI](https://github.com/ChevvyOkK/miniscript/actions/workflows/ci.yml/badge.svg)

## Что это

Динамически типизированный язык с замыканиями, списками, словарями, `break` и `continue`. Полное описание и грамматика в EBNF: [docs/language.md](docs/language.md). Байткод описан в [docs/bytecode.md](docs/bytecode.md).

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

// списки, словари, циклы, break и continue
let m = { name: "miniscript", answer: 41 };
m.version = "0.3";
for k in keys(m) {
    if k == "name" { continue; }
    print k;                            // answer, version
}
```

Больше примеров в [examples/](examples): `fib`, `closures`, `quicksort`, `primes`, `collections`, `loops`. Каждый запускается в CI на обоих бэкендах и сравнивается с `.out`.

Синтаксические ошибки собираются все сразу, с подчёркиванием:

```
error: expected expression, found ';'
 --> demo.ms:2:9
  |
2 | let y = ;
  |         ^
```

Ошибки времени выполнения печатают стек вызовов (одинаково на обоих бэкендах):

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

После сборки `cmake --build build --config Release` команда
`cpack --config build/CPackConfig.cmake -C Release -G ZIP -B dist` создаёт архив с CLI и примерами.
Windows и Linux получают такие архивы в артефактах CI. Из корня распакованного архива:

```bash
./bin/miniscript examples/closures.ms
./bin/miniscript --backend=tree examples/closures.ms
./bin/miniscript --dis examples/closures.ms
```

На Windows используйте `./bin/miniscript.exe`. Первые две команды должны дать одинаковый вывод,
его эталон лежит в `examples/closures.out`. Третья команда показывает инструкции VM.

```
miniscript file.ms                # выполнить (бэкенд vm по умолчанию)
miniscript --backend=tree file.ms # выполнить tree-walker-ом
miniscript --dis file.ms          # показать байткод
miniscript --ast file.ms          # синтаксическое дерево
miniscript --tokens file.ms       # токены
miniscript --gc-stress file.ms    # VM собирает мусор после каждого выделения
miniscript                        # REPL (одна инструкция на строку, `;` в конце можно опустить)
```

Коды выхода: 0 успех, 65 синтаксическая ошибка, 70 ошибка времени выполнения, 66 файл не найден.

## Архитектура

```
                 исходный текст
                       |
                     Lexer ---------------------------+
                       |                              |
                  токены (Span)                       |
                       |                              v
                     Parser ---------------------> Diagnostic
                       |                       (позиция, ^^^, help)
                      AST  (std::variant)
                       |
          +------------+---------------+
          |                            |
     Interpreter                   Compiler
   (tree-walker,                       |
 shared_ptr-значения)            байткод (Chunk)
          |                            |
          |                       VM (стек, кадры, upvalue)
          |                            |
          |                       Heap + mark-and-sweep GC
          +------------+---------------+
                       |
        RuntimeError + стек вызовов (общий формат)
```

| Файл | Роль |
| --- | --- |
| `src/lexer.*` | токены с позициями (строка и колонка в символах UTF-8); не бросает исключений, собирает все ошибки |
| `src/parser.*` | рекурсивный спуск для инструкций, Pratt для бинарных операторов, panic-mode восстановление |
| `src/ast.hpp` | AST на `std::variant` ([ADR 0001](docs/adr/0001-ast-representation.md)) |
| `src/interpreter.*`, `src/value.*`, `src/environment.hpp` | tree-walker: значения на `std::variant`, области видимости |
| `src/compiler.*`, `src/bytecode.hpp` | AST в байткод; локальные, upvalue, циклы, `break`/`continue` |
| `src/vm.*`, `src/vm_value.*` | стековая VM, объекты кучи, сборщик мусора |
| `src/engine.*` | единый интерфейс над двумя бэкендами |
| `src/stdlib.*` и natives в `vm.cpp` | `len push keys str num clock range` (дважды: по одному набору на бэкенд) |
| `bench/` | бенчмарки: tree-walker против VM |

Разбор по вехам для чтения кода: [M1](docs/review-M1.md), [M2](docs/review-M2.md), [M3](docs/review-M3.md), [M4](docs/review-M4.md), [M5](docs/review-M5.md), [M6](docs/review-M6.md). Вопросы к собеседованию: [docs/interview-notes.md](docs/interview-notes.md).

## Сборка

Нужны CMake 3.20+ и компилятор с C++20 (GCC 11+, Clang 14+, MSVC 2022).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --build-config Release --output-on-failure
./build/bench/miniscript_bench 3     # бенчмарки
```

Предупреждения компилятора считаются ошибками (`-DMS_WERROR=OFF` отключает). Сборка с AddressSanitizer и UBSan: `-DMS_SANITIZE=ON` (GCC/Clang). Юнит-тесты на doctest подтягиваются через FetchContent.

## Тесты

94 тест-кейса, 621 проверка (doctest): лексер 17, парсер 29, интерпретатор 33, golden-прогон примеров 1 (6 программ на двух бэкендах), сравнение бэкендов 7, сборщик мусора 7. Всё выполняется в CI:

- Linux GCC, Linux Clang, Windows MSVC (Release, предупреждения как ошибки);
- Linux Clang с AddressSanitizer + UBSan + **LeakSanitizer**, плюс все примеры под `--gc-stress`;
- отдельное задание с бенчмарками.

### Fuzzing парсера

Сборка требует Clang с libFuzzer, ASan и UBSan. CI начинает с примеров языка и выполняет 20 000 входов.

```bash
cmake -S . -B fuzz-build -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=RelWithDebInfo -DMS_FUZZ_PARSER=ON
cmake --build fuzz-build --target miniscript_parser_fuzz --parallel
mkdir -p fuzz-results/corpus
cp examples/*.ms fuzz-results/corpus/
./fuzz-build/miniscript_parser_fuzz -seed=4529 -max_len=4096 -timeout=5 -runs=20000 -artifact_prefix=fuzz-results/ fuzz-results/corpus
```

Прогон проверяет границы и порядок диагностик, их форматирование и обход успешно разобранного AST.
Сохранённый вход можно передать программе вместо каталога корпуса. Исполнение MiniScript в этот прогон не входит.
На Windows x64 подойдёт LLVM-MinGW с libFuzzer в комплекте. При конфигурации укажите его `clang++.exe`,
добавьте `bin` этого тулчейна в `PATH` и запускайте `miniscript_parser_fuzz.exe`.

## Бенчмарки

Tree-walker против байткодовой VM, одни и те же программы, лучшее из 3 запусков, сборка Release. Запуск на GitHub-hosted runner `ubuntu-latest` (4 vCPU, 16 ГБ; CPU в этом запуске AMD EPYC 7763; gcc 15.2.0; железо раннеров GitHub меняется от запуска к запуску, поэтому смотрите на отношение, а не на миллисекунды). Исходники программ: [bench/bench.cpp](bench/bench.cpp). Вывод обоих бэкендов сверяется, при расхождении бенчмарк падает.

| Benchmark | Tree-walker, ms | Bytecode VM, ms | Speedup |
| --- | ---: | ---: | ---: |
| fib(30), рекурсивные вызовы | 644 | 149 | 4.3x |
| цикл с суммой, 3M итераций | 409 | 162 | 2.5x |
| конкатенация строк, 20k добавлений | 14 | 16 | 0.9x |
| вызовы замыкания, 1M | 236 | 74 | 3.2x |
| quicksort, 20k чисел | 192 | 71 | 2.7x |

VM быстрее в 2.5–4.3 раза на вызовах и циклах. На конкатенации строк выигрыша нет: оба бэкенда копируют строки, а у VM добавляется выделение объекта в куче и работа сборщика. Для VM это известное слабое место (нет ни интернирования строк, ни канатов).

## Engineering Decisions

- **Variant вместо иерархии для AST и значений** ([ADR 0001](docs/adr/0001-ast-representation.md)): набор узлов замкнутый, `std::visit` проверяет полноту при компиляции.
- **Pratt для выражений, рекурсивный спуск для инструкций, panic-mode восстановление:** одна проходка показывает все независимые синтаксические ошибки.
- **Один формат ошибок на два бэкенда.** Байткод хранит `Span` для каждого байта, и стек вызовов VM строится из позиций инструкций. Тесты сверяют сообщения, позиции и трассу двух бэкендов.
- **Две реализации значений.** Дерево на `shared_ptr`, VM на собственной куче. Это дало честное сравнение и нормальное место для GC; цена: стандартная библиотека написана дважды.
- **Upvalue в стиле clox:** открытый upvalue указывает на слот стека, при выходе значение переезжает внутрь. Замыкания, захватившие одну переменную, делят один upvalue; каждая итерация `for` получает свежую переменную.
- **Сборка мусора только в безопасных точках** (между инструкциями): нативным функциям не нужно регистрировать временные объекты. Режим стресса `--gc-stress` проверяет полноту корней.
- **Тесты, которые сравнивают, а не только проверяют:** golden-вывод примеров на двух бэкендах, одинаковые ошибки на двух бэкендах.
- **Разработка без локального компилятора.** Сборка и тесты проверялись только в GitHub Actions; CI на трёх компиляторах с `-Werror` и санитайзерами заменил локальный цикл.

## Known Limitations

- Нет модулей, файлового ввода-вывода, `break` с метками, отрицательных индексов, многострочного ввода в REPL.
- Числа это `double`; строки байтовые (индексация по байтам, не по символам Unicode).
- Лимит вызовов 500 на обоих бэкендах; до 256 локальных переменных и 256 захваченных на функцию, до 65 536 констант.
- Tree-walker использует подсчёт ссылок: список или словарь, содержащий сам себя, не освобождается до конца процесса (циклы «замыкание и область видимости» он разбирает при завершении интерпретатора). В VM такие циклы собирает GC.
- GC останавливает выполнение на время сборки, паузы не замеряются, порог по числу объектов, а не по байтам.
- Строки не интернируются и не имеют представления «верёвкой»: конкатенация в цикле квадратична.
- VM не оптимизирована: нет суперинструкций, глобальные переменные ищутся по хеш-таблице имён.
- Стандартная библиотека маленькая: `len push keys str num clock range`.

## Roadmap

- [x] M1: лексер, диагностика, CLI, CI (gcc, clang, MSVC, ASan/UBSan)
- [x] M2: парсер (Pratt + рекурсивный спуск), AST, восстановление после ошибок
- [x] M3: tree-walking интерпретатор, стек вызовов, stdlib, golden-тесты
- [x] M4: компилятор в байткод, стековая VM, upvalue, `break`/`continue`, дизассемблер
- [x] M5: mark-and-sweep GC, режим стресса, LeakSanitizer в CI
- [x] M6: бенчмарки, итоговая документация

Лицензия: MIT.
