# Simple Imperative Language (`sil`)

## Быстрый старт

```powershell
# Сборка
cmake -S . -B build
cmake --build build --config Debug

# Запуск
.\build\bin\Debug\sil.exe ast <file.json>     # распечатать AST
.\build\bin\Debug\sil.exe interp <file.json>  # исполнить AST напрямую
.\build\bin\Debug\sil.exe vm <file.json>      # скомпилировать в байткод и исполнить на VM
```

## Архитектура

```text
JSON ──► src/json_parser ──► AST (src/ast)
                               ├──► show()                  (sil ast)
                               ├──► src/ast_interpreter     (sil interp)
                               └──► src/compiler ──► src/vm (sil vm)
```

| Модуль | Основные файлы | Назначение |
| --- | --- | --- |
| `src/common` | `value.h`, `bin_op.h`, `bin_op_executor/`, `value_io/`, `io_providers/` | Единые типы `Value`/`BinOp`, выполнение бинарных операций, парсер/принтер ввода-вывода, интерфейсы и `cli/`-реализации IO |
| `src/ast` | `ast.h`, `commons/`, `expressions/`, `statements/`, `patterns/` | Узлы AST и печать `show()` |
| `src/json_parser` | `ast_json.{h,cpp}` | Единственный парсер и валидатор JSON → AST |
| `src/ast_interpreter` | `interpreter.{h,cpp}`, `calls_stack/` | Прямое исполнение AST (`sil::ast_interp`) |
| `src/compiler` | `compiler.{h,cpp}` | Компиляция `const Stmt&` → `std::vector<Command>` |
| `src/vm` | `interpreter.{h,cpp}`, `command.h`, `calls_stack/` | Стек-машина (`sil::vm`) |
| `bin` | `main.cpp` | Единая точка входа `sil` |

## Поддерживаемый синтаксис -> JSON AST

Парсер `src/json_parser/ast_json.cpp` принимает JSON-представление AST

### Операторы (`stmt`) и объявления (`decl`)

| Конструкция языка | JSON-формат |
| --- | --- |
| `skip;` | `"skip"` или `{"skip": null}` |
| `read(x);` | `{"read": "x"}` |
| `write(e);` | `{"write": <expr>}` |
| `s1; s2` | `{"seq": {"left": <stmt>, "right": <stmt>}}` |
| `x = e;` | `{"assn": {"dst": "x", "src": <expr>}}` |
| `a[i] = e;` | `{"set": {"dst": <expr>, "idx": <expr>, "value": <expr>}}` |
| `while (c) body` | `{"while": {"cond": <expr>, "body": <stmt>}}` |
| `do body while (c);` | `{"do": {"body": <stmt>, "cond": <expr>}}` |
| `if (c) t else e` | `{"if": {"cond": <expr>, "then": <stmt>, "else": <stmt>}}` |
| `switch (e) { ... }` | `{"switch": {"scrutinee": <expr>, "branches": [{"pattern": <pat>, "branch": <stmt>}, ...]}}` |
| `{ decls? stmt+ }` | `{"scope": {"decls": [<decl>, ...], "body": <stmt>}}` |
| `var x;` | `{"name": "x", "spec": "var"}` |
| `var x = e;` | `{"name": "x", "spec": {"var": {"value": <expr>}}}` |
| `fun f(a, b) { ... }` | `{"name": "f", "spec": {"fun": {"args": ["a", "b"], "body": <stmt>}}}` |
| `f(a, b);` | `{"call": {"fun": "f", "args": [<expr>, ...]}}` |
| `return;` | `{"return": null}` |
| `return e;` | `{"return": {"expr": <expr>}}` |
| `for ({ init } cond; { step }) { body }` | `{"seq": {"left": <init>, "right": {"while": {"cond": <cond>, "body": {"seq": {"left": <body>, "right": <step>}}}}}}` |
| `if (c1) s1 elif (c2) s2 else s3` | `{"if": {"cond": <c1>, "then": <s1>, "else": {"if": {"cond": <c2>, "then": <s2>, "else": <s3>}}}}` |
| `x += e` | `{"assn": {"dst": "x", "src": {"binop": "+", "left": {"var": "x"}, "right": <e>}}}` |

### Выражения (`expr`)

| Конструкция языка | JSON-формат |
| --- | --- |
| `42` (`CONST`) | `{"const": 42}` |
| `"hi"` (`STRING`) | `{"string": "hi"}` |
| `x` (`IDENT`) | `{"var": "x"}` |
| `a op b` (`BINOP`) | `{"binop": "<op>", "left": <expr>, "right": <expr>}` (`!!`, `&&`, `==`, `!=`, `<=`, `<`, `>=`, `>`, `+`, `-`, `*`, `/`, `%`) |
| `a[i]` | `{"elem": <expr>, "index": <expr>}` |
| `a.length` | `{"length": <expr>}` |
| `[e1, e2]` | `{"array": [<expr>, ...]}` |
| `Tag(e1, e2)` (`UIDENT`) | `{"sexp": "Tag", "args": [<expr>, ...]}` |
| `f(e1, e2)` | `{"call": {"fun": "f", "args": [<expr>, ...]}}` |

### Шаблоны (`pattern`)

| Шаблон языка | JSON-формат |
| --- | --- |
| `_` | `{"wildcard": null}` |
| `42` | `42` |
| `"hi"` | `"hi"` |
| `#int` | `"#int"` |
| `#array` | `"#array"` |
| `#string` | `"#string"` |
| `#sexp` | `"#sexp"` |
| `x @ pat` | `{"bind": {"name": "x", "pattern": <pat>}}` |
| `[p0, p1]` | `{"array": [<pat>, ...]}` |
| `Tag(p0, p1)` | `{"sexp": "Tag", "args": [<pat>, ...]}` |
| `p1 : p2` | `{"sexp": "cons", "args": [p1, p2]}` |

## Обозначения стек-машины (VM)

### Адресация переменных (`Location`)
- `GlobLoc{name}` - глобальная переменная (и переменные уровня `main`; при перекрытии имён получают суффикс `name#0`, `name#1`, …)
- `ArgLoc{index}` - аргумент текущего фрейма функции (0-indexed)
- `LocalLoc{index}` - локальный слот текущего фрейма (переиспользуется после выхода из `scope`)

### Инструкции (`Operation`)
| Команда | Аргумент | Действие |
| --- | --- | --- |
| `Read` | - | Читает значение на стек |
| `Write` | - | Печатает вершину и снимает |
| `Ld` | `Location` | Загрузить переменную на стек |
| `St` | `Location` | Сохранить вершину со стека |
| `Const` | `int64_t` | Положить число на стек |
| `String` | `string` | Положить строку на стек |
| `Array` | `count` | Снять `count` элементов, положить массив |
| `Sexp` | `{tag, count}` | Снять `count` элементов, положить sexp |
| `Length` | - | Заменить вершину на её длину |
| `Elem` | - | Доступ по индексу (`[obj, idx]`) |
| `Set` | - | Запись по индексу (`[obj, idx, val]`) |
| `Binop` | `BinOp` | Снять `rhs`, затем `lhs`, положить результат |
| `Label` | `label` | Объявить метку |
| `Jmp` | `label` | Безусловный прыжок |
| `Jz` | `label` | Прыжок, если вершина ложна (снимает условие) |
| `Jnz` | `label` | Прыжок, если вершина истинна (снимает условие) |
| `Patt` | `string` или `SexpArg` | Проверить тип или тег вершины (снимает значение, кладёт `0` или `1`) |
| `Dup` | - | Продублировать вершину стека |
| `Drop` | - | Снять вершину стека |
| `Func` | `FunRef{label, args_count}` | Положить ссылку на функцию на стек |
| `Begin` | `BeginArg{label, args, locals}` | Открыть фрейм, снять `args` со стека, выделить `locals` (заполнены `0`) |
| `Call` | `CallArg{label, args_count}` | Прямой вызов функции по метке |
| `CallInd` | `args_count` | Косвенный вызов: снять `FunRef` с вершины стека и вызвать |
| `MatchFail` | - | Ошибка `no match found` (если ни одна ветка `switch` не подошла) |
| `End` | - | Вернуться из функции (с вершиной стека или `0`), очистив фрейм до `stack_base` |

## Компиляция конструкций в байткод VM

### Общая раскладка программы
```text
Label "main"
Begin {"main", 0, max_locals}
  <код main>
End
<тела всех функций: Label, Begin, ..., Const 0, End>
```

### Выражения и операторы
| Конструкция | Команды стек-машины |
| --- | --- |
| `42` | `Const 42` |
| `"hi"` | `String "hi"` |
| `x` | `Ld loc(x)` |
| `a op b` | `compile(a)`, `compile(b)`, `Binop op` |
| `a[i]` | `compile(a)`, `compile(i)`, `Elem` |
| `a.length` | `compile(a)`, `Length` |
| `[e0, e1]` | `compile(e0)`, `compile(e1)`, `Array 2` |
| `Tag(e0, e1)` | `compile(e0)`, `compile(e1)`, `Sexp {Tag, 2}` |
| `read(x)` | `Read`, `St loc(x)` |
| `write(e)` | `compile(e)`, `Write` |
| `x = e` | `compile(e)`, `St loc(x)` |
| `dst[i] = v` | `compile(dst)`, `compile(i)`, `compile(v)`, `Set` |
| `if (c) t else e` | `compile(c)`, `Jz else`, `compile(t)`, `Jmp end`, `Label else`, `compile(e)`, `Label end` |
| `while (c) body` | `Jmp test`, `Label body`, `compile(body)`, `Label test`, `compile(c)`, `Jnz body` |
| `do body while (c)` | `Label start`, `compile(body)`, `compile(c)`, `Jnz start` |
| `return` | `Const 0`, `End` |
| `return e` | `compile(e)`, `End` |
| `scope { decls; body }` | 1) для всех `fun`: `register_fun`, `Func FunRef`, `St loc` <br> 2) компиляция не-`fun` `decls` <br> 3) компиляция тел `fun` <br> 4) `compile(body)` |
| `f(a, b)` (выражение) | `compile(a)`, `compile(b)`, `Ld loc(f)`, `CallInd 2` (или прямой `Call` из вложенной функции без замыкания) |
| `f(a, b);` (оператор) | то же + `Drop` |

### Шаблоны в `switch`
Перед ветками на стеке лежит `scrutinee`. Для каждой ветки создаются `fail_label` и отдельный `BlockScope`:
- Нужный подэлемент достаётся через `path`: `Dup`, затем для каждого индекса пути `Const idx; Elem`.
- При успехе ветки выполняется `branch` и `Jmp end_label`
- При провале - `Jz fail_label` к следующей ветке
- После всех веток: `MatchFail`, `Label end_label`, `Drop`

| Шаблон | Команды стек-машины |
| --- | --- |
| `_` | ничего (всегда проходит) |
| `#int` | `path`, `Patt "#int"`, `Jz fail` |
| `#array` | `path`, `Patt "#array"`, `Jz fail` |
| `#string` | `path`, `Patt "#string"`, `Jz fail` |
| `#sexp` | `path`, `Patt "#sexp"`, `Jz fail` |
| `42` | `path`, `Patt "#int"`, `Jz fail`, `path`, `Const 42`, `Binop ==`, `Jz fail` |
| `"hi"` | `path`, `Patt "#string"`, `Jz fail`, `path`, `String "hi"`, `Binop ==`, `Jz fail` |
| `x @ pat` | проверки `pat`, затем `path`, `St declare_var(x)` |
| `[p0, p1, ...]` | `path`, `Patt "#array"`, `Jz fail`, `path`, `Length`, `Const N`, `Binop ==`, `Jz fail`, затем проверки `p0`, `p1`, … с `path + [i]` |
| `Tag(p0, p1, ...)` | `path`, `Patt SexpArg{Tag, N}`, `Jz fail`, затем проверки `p0`, `p1`, … с `path + [i]` |

## Примеры: код -> JSON -> стек-машина

### 1. Цикл `while`

**Код:**
```text
{
    var n;
    n = 3;
    while (n > 0) {
        write(n);
        n = n - 1;
    }
}
```

**JSON:**
```json
{
  "scope": {
    "decls": [
      { "name": "n", "spec": "var" }
    ],
    "body": {
      "seq": {
        "left": { "assn": { "dst": "n", "src": { "const": 3 } } },
        "right": {
          "while": {
            "cond": {
              "binop": ">",
              "left": { "var": "n" },
              "right": { "const": 0 }
            },
            "body": {
              "seq": {
                "left": { "write": { "var": "n" } },
                "right": {
                  "assn": {
                    "dst": "n",
                    "src": {
                      "binop": "-",
                      "left": { "var": "n" },
                      "right": { "const": 1 }
                    }
                  }
                }
              }
            }
          }
        }
      }
    }
  }
}
```

**Стек-машина:**
```text
Label "main"
Begin BeginArg{"main", 0, 0}
Const 0                  // var n; (по умолчанию 0)
St GlobLoc{"n"}
Const 3                  // n = 3;
St GlobLoc{"n"}
Jmp L_1                  // переход к проверке условия
Label L_0                // тело цикла while
Ld GlobLoc{"n"}
Write                    // write(n);
Ld GlobLoc{"n"}
Const 1
Binop BinOp::Subtract    // n - 1
St GlobLoc{"n"}          // n = n - 1;
Label L_1                // проверка условия while
Ld GlobLoc{"n"}
Const 0
Binop BinOp::Greater     // n > 0
Jnz L_0                  // если истина, повторяем тело
End
```

### 2. Функция как значение и косвенный вызов

**Код:**
```text
{
    fun f(x) { return x + 1; }
    var g;
    g = f;
    write(g(5));
}
```

**JSON:**
```json
{
  "scope": {
    "decls": [
      {
        "name": "f",
        "spec": {
          "fun": {
            "args": ["x"],
            "body": {
              "return": {
                "expr": {
                  "binop": "+",
                  "left": { "var": "x" },
                  "right": { "const": 1 }
                }
              }
            }
          }
        }
      },
      { "name": "g", "spec": "var" }
    ],
    "body": {
      "seq": {
        "left": { "assn": { "dst": "g", "src": { "var": "f" } } },
        "right": { "write": { "call": { "fun": "g", "args": [{ "const": 5 }] } } }
      }
    }
  }
}
```

**Стек-машина:**
```text
Label "main"
Begin BeginArg{"main", 0, 0}
Func FunRef{"Lf_0", 1}   // кладём ссылку на функцию f
St GlobLoc{"f"}          // сохраняем f в таблицу переменных
Const 0                  // var g; (по умолчанию 0)
St GlobLoc{"g"}
Ld GlobLoc{"f"}          // g = f;
St GlobLoc{"g"}
Const 5                  // аргумент вызова
Ld GlobLoc{"g"}          // загружаем вызываемую функцию из g
CallInd 1                // косвенный вызов с 1 аргументом
Write                    // write(g(5));
End

Label "Lf_0"             // тело функции f(x)
Begin BeginArg{"Lf_0", 1, 0}
Ld ArgLoc{0}             // параметр x
Const 1
Binop BinOp::Add         // x + 1
End                      // return x + 1;
Const 0                  // неявный return 0
End
```

### 3. `switch` с шаблонами

**Код:**
```text
switch (a) {
    case [1, x @ #int] -> write(x)
  | case _ -> write(0)
}
```

**JSON:**
```json
{
  "switch": {
    "scrutinee": { "var": "a" },
    "branches": [
      {
        "pattern": {
          "array": [
            1,
            { "bind": { "name": "x", "pattern": "#int" } }
          ]
        },
        "branch": { "write": { "var": "x" } }
      },
      {
        "pattern": { "wildcard": null },
        "branch": { "write": { "const": 0 } }
      }
    ]
  }
}
```

**Стек-машина:**
```text
Label "main"
Begin BeginArg{"main", 0, 0}
Ld GlobLoc{"a"}          // scrutinee остаётся на стеке на время switch

// case [1, x @ #int]
Dup                      // копируем a
Patt "#array"            // проверка, что это массив
Jz L_1                   // если нет, идём к следующей ветке
Dup
Length
Const 2
Binop BinOp::Equal       // проверка длины == 2
Jz L_1
Dup
Const 0
Elem
Patt "#int"              // проверка, что a[0] это число
Jz L_1
Dup
Const 0
Elem
Const 1
Binop BinOp::Equal       // проверка a[0] == 1
Jz L_1
Dup
Const 1
Elem
Patt "#int"              // проверка, что a[1] это число
Jz L_1
Dup
Const 1
Elem
St GlobLoc{"x"}          // x @ #int (сохраняем a[1] в x)
Ld GlobLoc{"x"}
Write                    // write(x)
Jmp L_0                  // выход из switch
Label L_1

// case _
Const 0
Write                    // write(0)
Jmp L_0                  // выход из switch
Label L_2

MatchFail                // ошибка, если ни одна ветка не подошла
Label L_0
Drop                     // снимаем scrutinee со стека
End
```
