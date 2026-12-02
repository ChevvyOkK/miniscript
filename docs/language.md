# Язык MiniScript

Небольшой динамически типизированный язык с лексической областью видимости и замыканиями. Этот документ описывает язык целиком; что из описанного уже реализовано, см. раздел «Состояние» в README.

## Лексика

- Пробелы и переводы строк ничего не значат. Инструкции заканчиваются `;`.
- Комментарий: `//` до конца строки.
- Идентификатор: `[A-Za-z_][A-Za-z0-9_]*`.
- Ключевые слова: `let fn if else while for in return break continue true false nil and or print`.
- Число: `123`, `3.14` (всегда `double`). Запись `1.` или `.5` не допускается; `12abc` является ошибкой.
- Строка: `"..."` на одной строке. Экранирования: `\n \t \r \0 \" \\`.

## Типы значений

| Тип | Примеры | Заметки |
| --- | --- | --- |
| `nil` | `nil` | единственное «пустое» значение |
| bool | `true`, `false` | |
| number | `1`, `2.5` | `double`; целые печатаются без `.0` |
| string | `"abc"` | неизменяемая; байтовая (UTF-8 хранится как есть) |
| list | `[1, "a", [2]]` | изменяемая, ссылочная семантика |
| map | `{ name: "x", "k": 1 }` | ключи только строки; `keys()` возвращает их по возрастанию |
| function | `fn(a) { return a; }` | замыкание, значение первого класса |

Ложными являются только `nil` и `false`. Всё остальное (включая `0` и `""`) истинно.

## Грамматика (EBNF)

```ebnf
program     = { declaration } EOF ;

declaration = letDecl | fnDecl | statement ;
letDecl     = "let" IDENT [ "=" expression ] ";" ;
fnDecl      = "fn" IDENT function ;
function    = "(" [ IDENT { "," IDENT } ] ")" block ;

statement   = exprStmt | printStmt | ifStmt | whileStmt | forStmt
            | returnStmt | breakStmt | continueStmt | block ;
exprStmt    = expression ";" ;
printStmt   = "print" expression ";" ;
ifStmt      = "if" expression block [ "else" ( ifStmt | block ) ] ;
whileStmt   = "while" expression block ;
forStmt     = "for" IDENT "in" expression block ;
returnStmt  = "return" [ expression ] ";" ;
breakStmt   = "break" ";" ;
continueStmt = "continue" ";" ;
block       = "{" { declaration } "}" ;

expression  = assignment ;
assignment  = ( variable | index ) "=" assignment | logicOr ;
logicOr     = logicAnd { "or" logicAnd } ;
logicAnd    = equality { "and" equality } ;
equality    = comparison { ( "==" | "!=" ) comparison } ;
comparison  = term { ( "<" | "<=" | ">" | ">=" ) term } ;
term        = factor { ( "+" | "-" ) factor } ;
factor      = unary { ( "*" | "/" | "%" ) unary } ;
unary       = ( "-" | "!" ) unary | postfix ;
postfix     = primary { "(" [ arguments ] ")" | "[" expression "]" | "." IDENT } ;
arguments   = expression { "," expression } ;
primary     = NUMBER | STRING | "true" | "false" | "nil" | IDENT
            | "(" expression ")" | list | map | "fn" function ;
list        = "[" [ expression { "," expression } [ "," ] ] "]" ;
map         = "{" [ entry { "," entry } [ "," ] ] "}" ;
entry       = ( IDENT | STRING ) ":" expression ;
variable    = IDENT ;
index       = postfix, оканчивающийся на "[" expression "]" или "." IDENT ;
```

Замечания:

- `{` в начале инструкции всегда открывает блок. Чтобы использовать литерал словаря как инструкцию-выражение, оберните его в скобки.
- Условия `if` и `while` пишутся без обязательных скобок; тело всегда блок в фигурных скобках.
- `a.name` является синтаксическим сахаром для `a["name"]`.
- Приоритеты операторов (от низкого к высокому): `=`, `or`, `and`, `== !=`, `< <= > >=`, `+ -`, `* / %`, унарные `- !`, вызов/индекс/точка.

## Семантика

- `let x = e;` создаёт переменную в текущей области; повторный `let` с тем же именем в той же области просто заменяет переменную; `let x;` без значения даёт `nil`.
- `x = e;` присваивает ближайшей существующей переменной; если её нет, это ошибка времени выполнения.
- Блок открывает новую область. Функции захватывают окружение, в котором созданы (замыкания).
- `+` складывает числа, конкатенирует две строки или два списка (результат новый список); смешение типов даёт ошибку.
- Сравнения `< <= > >=` работают для двух чисел или двух строк. `==` сравнивает числа, строки, bool и nil по значению, списки, словари и функции по ссылке.
- `/` и `%` на нуле дают ошибку времени выполнения. `%` для чисел берёт остаток `fmod`.
- `and` и `or` вычисляют правый операнд лениво и возвращают один из операндов.
- `for x in e { }` перебирает список (элементы), строку (символы-байты как строки длины 1) или словарь (ключи по возрастанию).
- Индексирование списка и строки начинается с 0; индекс обязан быть целым числом в диапазоне, иначе ошибка. Отсутствующий ключ словаря даёт `nil`.
- Глубина вызовов ограничена 500; превышение даёт ошибку времени выполнения со стеком вызовов.
- `break` выходит из ближайшего цикла, `continue` переходит к следующей итерации. Вне цикла (в том числе в функции, объявленной внутри цикла) это синтаксическая ошибка.

## Стандартная библиотека

| Функция | Описание |
| --- | --- |
| `len(x)` | длина строки, списка или словаря |
| `push(list, v)` | добавляет в конец списка, возвращает `nil` |
| `keys(map)` | список ключей по возрастанию |
| `str(x)` | строковое представление значения (строки внутри списков и словарей печатаются в кавычках) |
| `num(x)` | число из строки (`nil`, если не число) или из числа |
| `clock()` | секунды процессорного времени как число |
| `range(a, b)` | список `a, a+1, ..., b-1` |

## Примеры

```
let x = 10;
let name = "мир";
print "привет, " + name;

fn fib(n) {
    if n < 2 { return n; }
    return fib(n - 1) + fib(n - 2);
}
print fib(20);

fn counter() {
    let n = 0;
    return fn() { n = n + 1; return n; };
}
let c = counter();
c();
print c();            // 2

let xs = [3, 1, 2];
push(xs, 0);
for v in xs { print v; }

let user = { name: "Pavel", langs: ["C++", "TS"] };
user.rank = 1;
print keys(user);     // ["langs", "name", "rank"]
```
