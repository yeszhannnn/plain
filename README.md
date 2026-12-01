# Plain

**A new programming language for the age of AI.** A Plain program is a list of plain English
sentences, so a person reads exactly what a model wrote, and the model reads exactly what a person
meant. The compiler never guesses: if a sentence can be read two ways, it is an error that shows
both readings. A program that compiles means one thing, and it compiles through LLVM to a native
binary.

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

No type declarations, no braces. Types are inferred from use.

## Why a language for AI

Models now write much of the code, and people have to review it. Review is reading, and the easiest
thing to read is a sentence. But English is ambiguous, and a compiler that guesses what a sentence
meant will one day guess wrong without anyone noticing. Plain keeps the sentences and removes the
guessing:

- **Every reading is found.** The parser returns all parses of a sentence. More than one different
  meaning is a compile error with the readings listed:

  ```text
  program.eng, line 2:
  This sentence can mean 2 different things:
    1) say 1 plus (2 times 3)
    2) say (1 plus 2) times 3
  Please add brackets or rewrite it so that only one reading is possible.
  ```

- **You can see how it was read.** `plain explain` prints every sentence back with brackets that show
  what goes with what: `say (price times 3) and then ((price times 0.15) rounded).`
- **Mistakes are caught before running.** Types are checked across the whole program; money must be
  rounded before it is kept; work done in parallel is proven not to change anything outside itself.
- **Messages are plain English** and usually say how to write it instead:
  `"age" holds a whole number, so it can't become text.`
- **The meaning of words is frozen.** The vocabulary (`lexicon.json`) belongs to an edition (2026). A
  program that compiles today gives the same program in five years.

## For AI agents

- [AGENTS.md](AGENTS.md) teaches a model to write Plain. Every example in it is compiled and run by
  the tests.
- `python3 engc.py mcp` is a [Model Context Protocol](https://modelcontextprotocol.io) server with the
  tools `plain_check`, `plain_explain`, `plain_run` and `plain_guide`.
- `plain check program.eng --json` gives one line of JSON:
  `{"ok": false, "file": "program.eng", "line": 3, "message": "...", "ambiguous": true}`.
- `python3 engc.py lsp` is a language server: problems as you type, completion, and hovering over a
  sentence shows how it was read. `editors/vscode` is the VS Code extension (highlighting included).
- `python3 engc.py debug program.eng` steps through a program: breakpoints, names, the call stack.

## What the language has

| | |
|---|---|
| values | whole numbers, decimals, exact numbers (`0.1 exactly + 0.2 exactly is 0.3 exactly`), text (UTF-8), yes/no, lists, tables, exact money in 8 currencies |
| your own types | `a book has a title and a year`; kinds of kinds (`a dog is a kind of animal`), versions of a command for each kind; one-of kinds (`a shape is either a circle or a square`) whose commands must handle every choice; values that may be nothing only where the type says so (`a phone (text or nothing)`, `defaulting to`) |
| functions | commands and functions written as phrases, recursion, generic functions, functions as values (`a function that turns x into x times 2`), your own adjectives (`a number is even if it mod 2 is 0`); command words can be names (`set output to 5`) |
| text | Unicode-aware case, splitting, joining; patterns (`x matches the pattern "\\d+"`, `every match of the pattern … in x`), checked when compiling |
| control | `if` / `otherwise`, loops over lists, ranges and conditions, `try` with kinds of errors |
| lists | sorting by any key, `every x in xs where …`, `… for every x in xs`, `the x in xs with the largest …` |
| parallel | `… for every x in xs, at the same time` runs in threads; `set job to …, in the background` and `the result of job`; both checked to be safe |
| dates and times | ISO 8601 text: `3 days after d`, `the days between a and b`, `d in the time zone "Asia/Almaty"`, formats; the time zone database is read the same way everywhere |
| outside world | files, JSON straight into your types or read by paths (`the number at the path "days.2.max" in reply`), HTTP, the time, environment variables, shell commands |
| sites | `when someone opens "/notes/{id}"`, forms, redirects, per-visitor memory, pages built from sentences (`a page titled … with a heading saying …`) that install on phones, HTML templates, accounts with password hashes, SQLite with `?` parameters only; requests are received and answered in parallel |
| other languages | `the C function "cbrt" from "m" taking a decimal and giving back a decimal`, `the Python function "statistics.median" …` |
| modules and packages | `use "helpers.eng"`, `use "https://…/geometry.eng"`, `use the package "stats" version "1"` from a registry with starter packages (`stats`, `geometry`, `validate`, `csv`, `calendar`: [registry/](registry/README.md)); `plain get` and a SHA-256 lock file |
| platforms | Linux natively (macOS should work but is not tested yet); `--target wasm` (WebAssembly, runs in wasmtime or Node) and `--target windows` (cross-built with MinGW-w64) for programs without network, sites, databases or Python |

The full reference is [SPEC.md](SPEC.md); [BLUEPRINT.md](BLUEPRINT.md) describes the compiler.

## Install

```bash
curl -fsSL https://raw.githubusercontent.com/yeszhannnn/plain/main/install.sh | sh
```

The installer takes the newest release for Linux or macOS (x86_64 or arm64), checks its SHA-256, puts `plain` in
`~/.local/bin` and says what else building programs needs. Releases are built by
`.github/workflows/release.yml` when a version tag is pushed. Or build it from the source:

| For | You need |
|---|---|
| the `plain` compiler | Rust 1.75+ (`cargo`) |
| building programs | clang 15+, Boehm GC (`libgc`); libcurl for HTTP, SQLite for databases |
| faster binaries (optional) | lld (link-time optimization) |
| the reference compiler and interpreter `engc.py`, the MCP and LSP servers | Python 3 (tested on 3.13) |

```bash
# Ubuntu / Debian
sudo apt install clang lld libgc-dev libcurl4-openssl-dev libsqlite3-dev
curl https://sh.rustup.rs -sSf | sh

# macOS
xcode-select --install
brew install bdw-gc rust
export CPATH="$(brew --prefix)/include" LIBRARY_PATH="$(brew --prefix)/lib"   # so clang finds the GC
```

```bash
git clone https://github.com/yeszhannnn/plain
cd plain
cargo install --path compiler-rs        # puts plain in ~/.cargo/bin
```

On Windows use WSL. Programs can be built for Windows from Linux (`--target windows`); CI runs the examples built
this way on Windows and compares what they print.

## Quick start

```bash
echo 'say "Hello" five times.' > hello.eng
plain run hello.eng                 # build into a temporary folder and run
plain build hello.eng -o hello      # build an executable
./hello
```

## Try it in a browser

```bash
python3 tools/playground.py --port 8000     # then open http://localhost:8000/playground
```

The site has a playground: write a program and run it, see every problem at once, or see how each sentence was
read. The server only compiles; the program runs in your browser as WebAssembly. See [site/README.md](site/README.md).

## Commands

```bash
plain run     FILE [ARGS...]    # build and run
plain build   FILE -o OUT       # build an executable (add --target wasm or --target windows)
plain check   FILE [--json]     # check only
plain explain FILE              # each sentence as the compiler read it
plain fmt     FILE [--check]    # the standard layout; words and meaning never change
plain get     FILE              # download the packages a program uses, write plain.lock
plain search  WORD              # find packages in the registry
plain core    FILE              # the Core IR
plain ir      FILE              # the LLVM IR
```

`engc.py` (Python) has the same commands and is the reference implementation; its `run` interprets the
program without building it, `debug` steps through it, and it also serves `mcp` and `lsp`. The two compilers give byte-for-byte
the same Core IR, LLVM IR, messages, `explain`, `fmt` and lock files; the tests check this.

## Speed

Five benchmarks, each written in Plain, C and Python (`bench/run.sh`, best of five runs):

| Benchmark | C | Plain | Python |
|---|---|---|---|
| sieve up to 5,000,000 | 0.03 s | 0.12 s | 1.82 s |
| n-body, 5 million steps | 0.29 s | 0.29 s | 21.15 s |
| fib(40), recursive | 0.28 s | 0.28 s | 11.28 s |
| 5 million words in a table | 0.11 s | 0.19 s | 1.41 s |
| text of a million numbers | 0.05 s | 0.09 s | 0.10 s |

On numbers and function calls Plain runs as fast as C. The sieve is 4× slower because a list of
numbers takes 8 bytes per item where C uses one. Details in [bench/README.md](bench/README.md).

## Examples

| File | Shows |
|---|---|
| `examples/library.eng` | your own kind, sorting by a field, filtering, the best by rating |
| `examples/kinds.eng` | kinds of kinds, versions by the real kind, a kind as an interface |
| `examples/functions.eng` | functions as values, closures, higher-order functions |
| `examples/parallel.eng` | work done at the same time |
| `examples/money.eng` | exact money and explicit rounding |
| `examples/patterns.eng` | patterns: finding, checking and replacing parts of text |
| `examples/anyjson.eng` | JSON of an unknown shape, read by paths |
| `examples/choices.eng` | values that may be nothing, one-of kinds |
| `examples/dates.eng` | dates, time zones, formats |
| `examples/words.eng` | your own adjectives, names of several words, kinds of errors |
| `examples/web/notes.eng` | a site with forms, a database and a template |
| `examples/bridge.eng` | calling C and Python |
| `examples/generic.eng` | things inside things, generic functions |
| `examples/errors.eng` | `try`, `fail with`, `the error` |
| `examples/weather.eng` | HTTP and JSON straight into your kind |
| `examples/wordcount.eng`, `todo.eng`, `quiz.eng` | files, arguments, questions and answers |
| `examples/modules/main.eng` | `use` |

## Tests and CI

```bash
python3 -m unittest discover tests
```

Every example runs through the interpreter, the binary from `engc.py` and the binary from `plain`, and
the output is compared with the recorded one. Other tests check that both compilers agree on every
program and every error, that AGENTS.md is correct, that `fmt` restores the layout of every example,
and that the vocabulary of the 2026 edition has not changed. HTTP, sites and packages are tested
against local servers, so no internet is needed. The tests need clang, libgc, libcurl, SQLite and cargo.

`.github/workflows/ci.yml` runs the tests on Linux (with WebAssembly and Windows builds) and runs the examples
built for Windows on Windows itself, where they print the same as on Linux. A macOS job builds and runs every
example natively where macOS runners are available (set the repository variable `PLAIN_MACOS` to `true`); it has
not run yet.

## Contributing and license

See [CONTRIBUTING.md](CONTRIBUTING.md). If a sentence sounds like normal English but the compiler does
not understand it, open an issue with the sentence: that is how the vocabulary grows, edition by edition.

Plain is licensed under either of the [MIT license](LICENSE-MIT) or the
[Apache License 2.0](LICENSE-APACHE), at your option.
