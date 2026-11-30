# Plain

**Новый язык программирования для эпохи ИИ.** Программа на Plain — это обычные английские
предложения, поэтому человек читает ровно то, что написала модель, а модель — ровно то, что имел в
виду человек. Компилятор никогда не угадывает: если предложение можно понять двумя способами, это
ошибка, и он показывает оба прочтения. Программа, которая скомпилировалась, значит одно, и через LLVM
она становится нативным исполняемым файлом.

[English version](README.md)

```text
a book has a title, an author, a year and a rating.

set books to an empty list.
add a new book with title "Dune", author "Frank Herbert", year 1965 and rating 4.5 to books.
add a new book with title "Emma", author "Jane Austen", year 1815 and rating 4.0 to books.
add a new book with title "Beloved", author "Toni Morrison", year 1987 and rating 4.4 to books.

sort books by year.
for every book in books, say the title of book and then "(" and then the year of book and then ")".

set modern to every book in books where the year of book is more than 1950.
say "After 1950:" and then the title of book for every book in modern.
say "Best rated:" and then the title of (the book in books with the highest rating).
```

Ни одного объявления типа и ни одной фигурной скобки: типы выводятся из использования.

## Почему язык для ИИ

Большую часть кода теперь пишут модели, а людям его проверять. Проверка — это чтение, а легче всего
читать предложения. Но английский двусмыслен, и компилятор, который угадывает смысл, однажды угадает
неверно, и никто этого не заметит. Plain оставляет предложения и убирает угадывание:

- **Находятся все прочтения.** Парсер возвращает все разборы предложения. Если смыслов больше одного,
  это ошибка компиляции со списком прочтений:

  ```text
  program.eng, line 2:
  This sentence can mean 2 different things:
    1) say 1 plus (2 times 3)
    2) say (1 plus 2) times 3
  Please add brackets or rewrite it so that only one reading is possible.
  ```

- **Видно, как прочитано.** `plain explain` печатает каждое предложение обратно со скобками, которые
  показывают, что к чему относится: `say (price times 3) and then ((price times 0.15) rounded).`
- **Ошибки ловятся до запуска.** Типы проверяются по всей программе; деньги нельзя сохранить, пока они
  не округлены; работа одновременно проверяется на то, что она ничего не меняет снаружи.
- **Сообщения на простом английском** и обычно говорят, как написать правильно:
  `"age" holds a whole number, so it can't become text.`
- **Смысл слов заморожен.** Словарь (`lexicon.json`) принадлежит редакции (2026). Программа, которая
  компилируется сегодня, через пять лет даст ту же программу.

## Для ИИ-агентов

- [AGENTS.md](AGENTS.md) учит модель писать на Plain. Каждый пример в нём компилируется и запускается
  в тестах.
- `python3 engc.py mcp` — сервер [Model Context Protocol](https://modelcontextprotocol.io) с
  инструментами `plain_check`, `plain_explain`, `plain_run` и `plain_guide`.
- `plain check program.eng --json` даёт одну строку JSON:
  `{"ok": false, "file": "program.eng", "line": 3, "message": "...", "ambiguous": true}`.
- `python3 engc.py lsp` — языковой сервер: ошибки при наборе, при наведении на предложение видно, как
  оно прочитано.

## Что есть в языке

| | |
|---|---|
| значения | целые и дробные числа, текст (UTF-8), да/нет, списки, таблицы, точные деньги в 8 валютах |
| свои типы | `a book has a title and a year`; виды видов (`a dog is a kind of animal`), версии команды для каждого вида |
| функции | команды и функции в виде фраз, рекурсия, обобщённые функции, функции как значения (`a function that turns x into x times 2`), свои прилагательные (`a number is even if it mod 2 is 0`) |
| управление | `if` / `otherwise`, циклы по спискам, диапазонам и условиям, `try` с видами ошибок |
| списки | сортировка по любому ключу, `every x in xs where …`, `… for every x in xs`, `the x in xs with the largest …` |
| одновременно | `… for every x in xs, at the same time` считается в потоках, безопасность проверяется |
| внешний мир | файлы, JSON прямо в свои типы, HTTP, время, переменные окружения, команды оболочки |
| сайты | `when someone opens "/notes/{id}"`, формы, перенаправления, память для каждого посетителя, HTML-шаблоны, SQLite только с параметрами `?` |
| другие языки | `the C function "cbrt" from "m" taking a decimal and giving back a decimal`, `the Python function "statistics.median" …` |
| модули и пакеты | `use "helpers.eng"`, `use "https://…/geometry.eng"` с `plain get` и файлом блокировки с SHA-256 |

Полная спецификация — [SPEC.md](SPEC.md), устройство компилятора — [BLUEPRINT.md](BLUEPRINT.md).

## Установка

| Для чего | Что нужно |
|---|---|
| компилятор `plain` | Rust 1.75+ (`cargo`) |
| сборка программ | clang 15+, Boehm GC (`libgc`); libcurl для HTTP, SQLite для баз данных |
| ускорение (необязательно) | lld (оптимизация при линковке) |
| эталонный компилятор и интерпретатор `engc.py`, серверы MCP и LSP | Python 3 (проверено на 3.13) |

```bash
# Ubuntu / Debian
sudo apt install clang lld libgc-dev libcurl4-openssl-dev libsqlite3-dev
curl https://sh.rustup.rs -sSf | sh

# macOS
xcode-select --install
brew install bdw-gc rust
```

```bash
git clone https://github.com/yeszhannnn/plain
cd plain
cargo install --path compiler-rs        # команда plain появится в ~/.cargo/bin
```

На Windows используйте WSL.

## Быстрый старт

```bash
echo 'say "Hello" five times.' > hello.eng
plain run hello.eng                 # собрать во временную папку и запустить
plain build hello.eng -o hello      # собрать исполняемый файл
./hello
```

## Команды

```bash
plain run     FILE [ARGS...]    # собрать и запустить
plain build   FILE -o OUT       # собрать исполняемый файл
plain check   FILE [--json]     # только проверить
plain explain FILE              # каждое предложение так, как его прочитал компилятор
plain fmt     FILE [--check]    # стандартная раскладка; слова и смысл не меняются
plain get     FILE              # скачать пакеты по адресам и записать plain.lock
plain core    FILE              # Core IR
plain ir      FILE              # LLVM IR
```

`engc.py` (на Python) понимает те же команды и остаётся эталонной реализацией; его `run` выполняет
программу интерпретатором без сборки, а ещё он запускает `mcp` и `lsp`. Оба компилятора выдают
побайтно одинаковые Core IR, LLVM IR, сообщения, `explain`, `fmt` и файлы блокировки; это проверяют
тесты.

## Скорость

Пять замеров, каждый написан на Plain, C и Python (`bench/run.sh`, лучшее из пяти запусков):

| Замер | C | Plain | Python |
|---|---|---|---|
| решето до 5 000 000 | 0.03 с | 0.12 с | 1.82 с |
| n-body, 5 млн шагов | 0.29 с | 0.29 с | 21.15 с |
| fib(40) рекурсией | 0.28 с | 0.28 с | 11.28 с |
| 5 млн слов в таблице | 0.11 с | 0.19 с | 1.41 с |
| текст из миллиона чисел | 0.05 с | 0.09 с | 0.10 с |

На числах и вызовах функций Plain идёт вровень с C. Решето отстаёт в 4 раза, потому что список чисел
занимает 8 байт на элемент, а C хранит решето в байтах. Подробности в [bench/README.md](bench/README.md).

## Примеры

| Файл | Что показывает |
|---|---|
| `examples/library.eng` | свой вид, сортировка по полю, отбор, лучший по рейтингу |
| `examples/kinds.eng` | виды видов, версии по настоящему виду, вид как интерфейс |
| `examples/functions.eng` | функции как значения, замыкания, функции высшего порядка |
| `examples/parallel.eng` | работа одновременно |
| `examples/money.eng` | точные деньги и явное округление |
| `examples/words.eng` | свои прилагательные, имена из нескольких слов, виды ошибок |
| `examples/web/notes.eng` | сайт с формами, базой данных и шаблоном |
| `examples/bridge.eng` | вызов C и Python |
| `examples/generic.eng` | вещи внутри вещей, обобщённые функции |
| `examples/errors.eng` | `try`, `fail with`, `the error` |
| `examples/weather.eng` | HTTP и JSON прямо в свой вид |
| `examples/wordcount.eng`, `todo.eng`, `quiz.eng` | файлы, аргументы, вопросы и ответы |
| `examples/modules/main.eng` | `use` |

## Тесты

```bash
python3 -m unittest discover tests
```

Каждый пример проходит через интерпретатор, через бинарник от `engc.py` и через бинарник от `plain`, и
вывод сравнивается с записанным. Другие тесты проверяют, что оба компилятора совпадают на каждой
программе и каждой ошибке, что AGENTS.md верен, что `fmt` восстанавливает раскладку каждого примера и
что словарь редакции 2026 не изменился. HTTP, сайты и пакеты проверяются на локальных серверах, интернет
не нужен. Для тестов нужны clang, libgc, libcurl, SQLite и cargo.

## Участие и лицензия

Смотрите [CONTRIBUTING.md](CONTRIBUTING.md). Если фраза звучит как нормальный английский, а компилятор
её не понял, создайте issue с этой фразой: так словарь пополняется от редакции к редакции.

Plain распространяется на условиях [лицензии MIT](LICENSE-MIT) или
[лицензии Apache 2.0](LICENSE-APACHE), на ваш выбор.
