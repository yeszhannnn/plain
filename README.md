# Plain

**Describe the product. That description is the program.**

You already describe software in English: to a colleague, in a spec, in a prompt for a model. Then that
description is thrown away, and what runs is code that nobody wrote by hand and few people read. In Plain the
description stays: you write what the product is (its screens, what is on them, what a tap does) in plain English
sentences, and that text compiles. There is no model at build time and no guessing: the same text gives the same
app every time, and a sentence that could mean two things is an error that shows both meanings.

This is a whole fitness tracker, [examples/apps/fitness.eng](examples/apps/fitness.eng):

```text
the app is called "Fit".
the app uses a dark theme with the accent color neon green.
the navigation bar has "Dashboard", "Add Workout" and "Analytics".

a workout has a name, a category, a duration (number), calories (number) and a time.

when someone opens the app
  set their nickname to "Alex".
  set their goal to 2000.
that's all.

on the "Dashboard" screen
  show a heading "Welcome back," and then their nickname.
  set burned to the sum of (the calories of w for every w in their workouts).
  show a progress ring of burned out of their goal with the label "kcal burned today".
  show a title "Recent Workouts".
  for every workout in their workouts
    show a card with the name of workout, the time of workout and the calories of workout and then "kcal".
  that's all.
that's all.

on the "Add Workout" screen
  show a heading "Add a workout".
  show a text box "Workout Name" as their entry.
  show a choice "Category" of "Cardio", "Strength" and "Flexibility" as their category.
  show a number box "Duration (min)" as their minutes.
  show a number box "Calories Burned" as their burn.
  show a button "Save Workout".
that's all.

when someone taps "Save Workout"
  if their entry is "", show a popup "Please name the workout.".
  otherwise
    add a new workout with name their entry, category their category, duration their minutes,
      calories their burn and time (the current moment written in the format "hh:mm") to their workouts.
    set their entry to "".
    show a popup "Workout saved successfully".
    go to the "Dashboard" screen.
  that's all.
that's all.

on the "Analytics" screen
  show a heading "Analytics".
  show a stat "Total time" with the sum of (the duration of w for every w in their workouts) and then "min".
  show a title "By category".
  for every category in ("Cardio", "Strength" and "Flexibility")
    set found to every w in their workouts where the category of w is category.
    show a stat category with the sum of (the calories of w for every w in found) and then "kcal".
  that's all.
that's all.
```

`plain run fitness.eng` starts it; open `http://localhost:8080` on a computer or a phone (where it can be added to
the home screen). `plain build fitness.eng -o fit` makes one native program of it.

<p>
<img src="site/pictures/fitness-dashboard.png" width="220" alt="The Dashboard screen: a progress ring and the recent workouts">
<img src="site/pictures/fitness-add.png" width="220" alt="The Add Workout screen: a form">
<img src="site/pictures/fitness-saved.png" width="220" alt="After saving: a popup and the new workout">
<img src="site/pictures/fitness-analytics.png" width="220" alt="The Analytics screen: totals by category">
</p>

## Why the description should be the code

With a model writing the code, the text a person really writes, and checks, is the description. Today it is a
prompt: it is not kept, two runs of it give two different programs, and nothing tells you which of its sentences
were understood the way you meant. Plain treats that description as the source:

- **It is kept and it is exact.** The app above is not generated from the text; it *is* the text. Change a sentence
  and the app changes in that one place.
- **The compiler never guesses.** The parser finds every reading of a sentence. A sentence with two meanings does
  not compile; the error lists both, and you (or the model) rewrite it:

  ```text
  program.eng, line 2:
  This sentence can mean 2 different things:
    1) say 1 plus (2 times 3)
    2) say (1 plus 2) times 3
  Please add brackets or rewrite it so that only one reading is possible.
  ```

- **You can see how it was read.** `plain explain` prints every sentence back with brackets, and for an app it shows
  the pages, forms and addresses each sentence became.
- **Mistakes are found before it runs.** A button that does nothing, a tap on a button no screen shows, a screen
  that doesn't exist, a value used as two different types, money that isn't rounded: each is a compile error in
  plain words that usually says how to write it instead.
- **A model writes it well, a person can read it.** A model can draft the description; `plain check --json` and the
  MCP server tell it exactly what is wrong, and you review sentences instead of code.

Underneath the screens is a whole programming language (types inferred from use, kinds of things, lists and
tables, functions, exact money, dates, files, JSON, HTTP, databases, work in parallel), compiled through LLVM to
native code as fast as C on numbers and calls. The same sentences that describe an app describe a command-line
tool or a site:

```text
a book has a title, an author, a year and a rating.
set books to an empty list.
add a new book with title "Dune", author "Frank Herbert", year 1965 and rating 4.5 to books.
add a new book with title "Beloved", author "Toni Morrison", year 1987 and rating 4.4 to books.
sort books by year.
for every book in books, say the title of book and then "(" and then the year of book and then ")".
say "Best rated:" and then the title of (the book in books with the highest rating).
```

## Apps

An app is a program with screens. What it can say:

| Sentence | What it does |
|---|---|
| `the app is called "Fit".` | the name in the title bar and on the home screen |
| `the app uses a dark theme with the accent color neon green.` | `dark` or `light`; a color by name (neon green, green, lime, teal, cyan, blue, indigo, purple, pink, red, orange, yellow, gray, black, white) or written like `"#22c55e"` |
| `the app uses the style "look.css".` | your own CSS, after the built-in style, from the served folder |
| `the navigation bar has "Dashboard" and "Analytics".` | a bar of screens at the bottom |
| `when someone opens the app … that's all.` | runs once for each visitor, before the first screen |
| `on the "Dashboard" screen … that's all.` | a screen, at the address `/dashboard`; the first screen is the home page |
| `show a heading …`, `show a title …`, `say …` | text; anything that can be said can be shown |
| `show a card with A, B and C.` | a card: the first line large, the others under it |
| `show a progress ring of X out of Y with the label "…".` | a ring filled X / Y |
| `show a stat "Total" with X.` | a name and a value on one line |
| `show a picture "logo.png" described as "The Shop logo".`, `show a link "Help" to "/help".` | a picture and a link |
| `show a text box "Name" as their name.` | also `number box`, `decimal box`, and `show a choice "Category" of "A", "B" and "C" as their category`; what is typed is kept in `their …` |
| `show a button "Save".` | a button; it needs `when someone taps "Save"` |
| `when someone taps "Save" … that's all.` | what a tap does; the boxes of that screen are already read into their names |
| `show a popup "Saved".` | a message shown once on the next screen (in a tap) |
| `go to the "Dashboard" screen.` | in a tap: the screen to show next; without it the same screen is shown again |

`their …` is what each visitor has (their workouts, their goal); `remember everything in "app.json".` keeps it on
disk between runs. `serve the files in the folder "public".` serves pictures, CSS, scripts and fonts. A second
example, [examples/apps/tip.eng](examples/apps/tip.eng), uses a light theme, its own style and a picture.

An app runs as a site: every screen is a page made on the server, and a tap sends the screen's form. That is why it
works the same on any phone or computer with a browser, with no JavaScript of its own. It also means each tap loads the next screen, and there are no app-store builds (see
"What is not there yet" in [SPEC.md](SPEC.md)).

## For AI agents

- [AGENTS.md](AGENTS.md) teaches a model to write Plain, apps included. The tests compile every example in it
  and run every one that is not a site or an app.
- `plain mcp` is a [Model Context Protocol](https://modelcontextprotocol.io) server with the
  tools `plain_check`, `plain_explain`, `plain_run` and `plain_guide`.
- `plain check program.eng --json` gives one line of JSON:
  `{"ok": false, "file": "program.eng", "line": 3, "message": "...", "ambiguous": true}`.
- `plain lsp` is a language server: problems as you type, completion, and hovering over a
  sentence shows how it was read. `editors/vscode` is the VS Code extension (highlighting included).

## What the language has

| | |
|---|---|
| apps | screens, cards, progress rings, stats, pictures, boxes to type in, choices, buttons, popups, navigation, themes, custom stylesheets and JSON APIs with generated OpenAPI documentation |
| values | whole numbers, decimals, exact numbers (`0.1 exactly + 0.2 exactly is 0.3 exactly`), text (UTF-8), yes/no, lists, tables, exact money in 8 currencies |
| your own types | `a book has a title and a year`; kinds of kinds (`a dog is a kind of animal`), versions of a command for each kind; one-of kinds (`a shape is either a circle or a square`) whose commands must handle every choice; values that may be nothing only where the type says so (`a phone (text or nothing)`, `defaulting to`) |
| functions | commands and functions written as phrases, recursion, generic functions, functions as values (`a function that turns x into x times 2`), your own adjectives (`a number is even if it mod 2 is 0`); command words can be names (`set output to 5`) |
| text | Unicode-aware case, splitting, joining; patterns (`x matches the pattern "\\d+"`, `every match of the pattern … in x`), checked when compiling |
| control | `if` / `otherwise`, loops over lists, ranges and conditions, `try` with kinds of errors |
| lists | sorting by any key, `every x in xs where …`, `… for every x in xs`, `the x in xs with the largest …` |
| parallel | `… for every x in xs, at the same time` runs in threads; `set job to …, in the background` and `the result of job`; both checked to be safe |
| dates and times | ISO 8601 text: `3 days after d`, `the days between a and b`, `d in the time zone "Asia/Almaty"`, formats; the time zone database is read the same way everywhere |
| outside world | files, JSON straight into your types or read by paths (`the number at the path "days.2.max" in reply`), HTTP, the time, environment variables, shell commands |
| sites | `when someone opens "/notes/{id}"`, forms, redirects, built-in HTTPS, per-visitor memory, pages built from sentences (`a page titled … with a heading saying …`) that install on phones, HTML templates, accounts with password hashes, SQLite with `?` parameters only; files from a folder (pictures, CSS, scripts, fonts); requests are received, worked on and answered in parallel; work on a schedule (`every 5 minutes, …`, `at 03:00 every day, …`) |
| other languages | `the C function "cbrt" from "m" taking a decimal and giving back a decimal`, `the Python function "statistics.median" …` |
| modules and packages | `use "helpers.eng"`, `use "https://…/geometry.eng"`, `use the package "stats" version "1"` from a registry with starter packages (`stats`, `geometry`, `validate`, `csv`, `calendar`: [registry/](registry/README.md)); `plain get` and a SHA-256 lock file |
| platforms | Linux and macOS natively; `--target wasm` (WebAssembly, runs in wasmtime or Node) and `--target windows` (cross-built with MinGW-w64) for programs without network, sites, databases or Python |

The full reference is [SPEC.md](SPEC.md); [BLUEPRINT.md](BLUEPRINT.md) describes the compiler.

## Install

```bash
curl -fsSL https://raw.githubusercontent.com/yeszhannnn/plain/main/install.sh | sh
```

That is all: Linux or macOS, x86_64 or arm64. The installer takes the newest release, checks its SHA-256, unpacks
it into `~/.plain`, puts `plain` in `~/.local/bin` and adds that folder to `PATH`. A release carries its own C
compiler (Zig's) and garbage collector, so nothing else needs installing: no clang, no Xcode, no packages.
Open a new terminal afterwards. To remove plain: `rm -rf ~/.plain ~/.local/bin/plain`.

To update an installation that has the command, run `plain update`. It installs the latest stable GitHub
release after checking the archive's SHA-256. If your installed version predates the command, run the
installation command above once after a release that includes it has been published.

`plain run` and `plain check` check for a newer release at most once every 24 hours and print a notice
to stderr when one is available. An unavailable network leaves the command's normal output alone.
Set `PLAIN_NO_UPDATE_CHECK=1` to skip the automatic check.

Programs that reach the network or a database use the computer's libcurl and SQLite, which macOS and almost every
Linux already have. On Windows use WSL. Programs can be built for Windows from Linux (`--target windows`).

To build plain from the source you need Rust 1.75+; building programs with it then needs clang 15+ and the Boehm GC
(`sudo apt install clang libgc-dev` on Ubuntu or Debian; `xcode-select --install` and `brew install bdw-gc` on
macOS, with `export CPATH="$(brew --prefix)/include" LIBRARY_PATH="$(brew --prefix)/lib"`):

```bash
git clone https://github.com/yeszhannnn/plain
cd plain
cargo install --path compiler-rs        # puts plain in ~/.cargo/bin
```

## Quick start

```bash
echo 'say "Hello" five times.' > hello.eng
plain run hello.eng                 # build into a temporary folder and run
plain build hello.eng -o hello      # build an executable
./hello
```

## Commands

```bash
plain update                    # update an installation from a release
plain run     FILE [ARGS...]    # build and run
plain build   FILE -o OUT       # build an executable (add --target wasm or --target windows)
plain deploy  FILE user@host    # build a site, install it on systemd and check its health
plain test    FILE              # run the app's tests with fresh state
plain debug   FILE [ARGS...]   # step through a native program, inspect names and set breakpoints
plain check   FILE [--json]     # check only
plain explain FILE              # each sentence as the compiler read it
plain fmt     FILE [--check]    # the standard layout; words and meaning never change
plain get     FILE              # download the packages a program uses, write plain.lock
plain search  WORD              # find packages in the registry
plain core    FILE              # the Core IR
plain ir      FILE              # the LLVM IR
plain mcp                       # the MCP server for AI agents (stdio)
plain lsp                       # the language server for editors (stdio)
```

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
| `examples/apps/fitness.eng` | an app: three screens, a form, a progress ring, popups, a navigation bar |
| `examples/apps/tip.eng` | an app with a light theme, its own stylesheet and a picture |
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

## Working on Plain

Everything above is the `plain` command. The repository also has a second, independent implementation of the
language, `engc.py` in Python: a reference compiler with an interpreter and a step-by-step debugger. It exists to
check `plain`. The two give byte-for-byte the same Core IR, LLVM IR, messages, `explain`, `fmt` and lock files, and
the tests check this on every example and every error. Working on the compiler needs Rust, Python 3, clang, lld,
libgc, libcurl and SQLite:

```bash
sudo apt install clang lld libgc-dev libcurl4-openssl-dev libsqlite3-dev
cargo build --release --manifest-path compiler-rs/Cargo.toml
python3 -m unittest discover tests
```

Every example runs through the interpreter, the binary from `engc.py` and the binary from `plain`, and
the output is compared with the recorded one. Other tests check that both compilers agree on every
program and every error, that AGENTS.md is correct, that `fmt` restores the layout of every example,
that the MCP and language servers of both answer the same, and that the vocabulary of the 2026 edition has not
changed. HTTP, sites and packages are tested against local servers, so no internet is needed.

`.github/workflows/ci.yml` runs the tests on Linux (with WebAssembly and Windows builds), runs the examples built
for Windows on Windows itself, and builds and runs every example on macOS. `.github/workflows/release.yml` builds
the release archives when a version tag is pushed, and tests each one before publishing it: the examples are built
with the `plain` inside it, `install.sh` installs it, and on Linux a program is built in a container that has no C
compiler.

The site has a playground: write a program and run it in the browser as WebAssembly. Its server is
`tools/playground.py` (`python3 tools/playground.py --port 8000`, then open http://localhost:8000/playground); see
[site/README.md](site/README.md).
