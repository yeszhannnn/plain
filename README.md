<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset=".github/readme/plain-dark.png">
    <img alt="Plain — Build full-stack apps in English" src=".github/readme/plain-light.png" width="936">
  </picture>
</h1>

<p align="center">
  <strong>Describe your web app the way you’d brief a coding agent.</strong><br>
  Write the screens, the data, and what happens when someone clicks.<br>
  Those sentences run the pages, the database, and the API.
</p>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset=".github/readme/interface-dark.png">
    <img alt="Interface · Screens, forms and charts" src=".github/readme/interface-light.png" width="223" height="53">
  </picture>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset=".github/readme/backend-dark.png">
    <img alt="Backend · SQLite and JSON APIs" src=".github/readme/backend-light.png" width="223" height="53">
  </picture>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset=".github/readme/tooling-dark.png">
    <img alt="Tooling · Check, explain and run" src=".github/readme/tooling-light.png" width="223" height="53">
  </picture>
</p>

<p align="center">
  <strong><a href="AGENTS.md">Learn to write Plain</a></strong> ·
  <a href="#examples">Examples</a> ·
  <a href="#install">Install</a> ·
  <a href="site/README.md">Docs &amp; playground</a>
</p>

## Build a shared reading list

Add a book and it appears on the same page. Plain stores the list in SQLite and serves it as JSON at `/api/books`.

```plain
the app is called "Reading List".
the app uses a light theme with the accent color violet.

a book has a title.
the app keeps books in the database "reading-list.db".
add a new book with title "The Hobbit" to the books.
add a new book with title "Piranesi" to the books.

on the "Books" screen
  show a heading "Reading List".
  show a text box "Book title" as their draft, required.
  show a button "Add book".
  for every book in the books, show a card with the title of book.
that's all.

when someone taps "Add book"
  add a new book with title their draft to the books.
  set their draft to "".
that's all.

the app answers "/api/books" with the books as json.
```

Plain supports defined English sentence patterns. Follow the writing guide or share it with your coding agent. Use `plain check` to catch syntax and wiring problems and `plain explain` to see how Plain read a sentence. [Writing guide](AGENTS.md)

### Run the example

On Linux or macOS, install Plain below, clone the repository, and run the example.

```bash
git clone https://github.com/yeszhannnn/plain.git
cd plain
plain run examples/apps/reading-list.eng
```

Open the app and add a title. The books stay in the list after you restart the server. [App](http://localhost:8080) · [JSON API](http://localhost:8080/api/books) · [Source](examples/apps/reading-list.eng)

## Examples

**December Budget** calculates monthly spending from a shared SQLite ledger. **Habits** tracks progress and saves changes for each visitor.

<p align="center">
  <img alt="December Budget on mobile at left and the Habits desktop dashboard at right" src=".github/readme/budget-habits.png" width="860">
</p>

[December Budget source](examples/apps/budget.eng) · [Full mobile screenshot](.github/readme/budget-mobile.png) · [Habits source](examples/apps/habits.eng) · [Full desktop screenshot](.github/readme/habits.png)

**Studio** shows class availability and lets visitors book a spot. Each booking updates the availability shown to other visitors.

<p align="center">
  <a href=".github/readme/studio.png"><img alt="Studio class schedule with four classes labeled Open, Few spots, or Full" src=".github/readme/studio.png" width="868"></a>
</p>

[Studio source](examples/apps/studio.eng)

## Install

Install Plain on **Linux or macOS** (x86‑64 or ARM64), or on **Windows x64** from Git Bash. The release includes a C compiler and garbage collector.

```bash
curl -fsSL https://raw.githubusercontent.com/yeszhannnn/plain/main/install.sh | sh
```

On **Windows x64** you can also install directly from PowerShell.

```powershell
irm https://raw.githubusercontent.com/yeszhannnn/plain/main/install.ps1 | iex
```

Open a new terminal and run `plain --version`. The web app runtime is available on Linux and macOS. The native Windows release supports command-line programs. [Platform support](SPEC.md#121-other-platforms)

<details>
<summary>Update Plain or build from source</summary>

On Linux and macOS, release installations that include the updater can run `plain update`. If your version predates the command, repeat the install command after a release that includes it is published. `plain run` and `plain check` can show a release notice at most once every 24 hours. Set `PLAIN_NO_UPDATE_CHECK=1` to disable it. On Windows, rerun the installer to update.

For the source build, install Rust. For native programs also install Clang, LLD, and Boehm GC. On Ubuntu or Debian use `sudo apt install clang lld libgc-dev`. On macOS install the Xcode command-line tools and `brew install bdw-gc`, then set `CPATH="$(brew --prefix)/include"` and `LIBRARY_PATH="$(brew --prefix)/lib"`.

```bash
git clone https://github.com/yeszhannnn/plain
cd plain
cargo install --locked --path compiler-rs
```

See [releases](https://github.com/yeszhannnn/plain/releases) and [other build targets](SPEC.md#121-other-platforms).

</details>

## What you can build

| Use case | Start with | What it demonstrates |
| --- | --- | --- |
| Web app | [Reading List](examples/apps/reading-list.eng) or [Team](examples/apps/team.eng) | Screens, forms, persistence, and account roles |
| Website or API | [Notes](examples/web/notes.eng) or [Shards API](examples/apps/api.eng) | HTTP routes, SQLite, templates, and generated OpenAPI docs |
| Command-line tool | [Word count](examples/wordcount.eng) or [Library](examples/library.eng) | Arguments, files, records, sorting, and filtering |

The language also includes [exact money](examples/money.eng), [date and time conversions](examples/dates.eng), [parallel work](examples/parallel.eng), and [calls into C and Python](examples/bridge.eng). Browse the [examples](examples/) or jump to the [app reference](SPEC.md#974-apps).

## Tools

| Command | Use it to |
| --- | --- |
| `plain run FILE` / `plain build FILE -o OUT` | Run a program or keep its native executable |
| `plain check FILE [--json]` | Check syntax, types, and app wiring |
| `plain explain FILE` / `plain fmt FILE` | Inspect the compiler’s reading or format the source |
| `plain test FILE` / `plain debug FILE` | Run app scenarios or step through a native program |
| `plain deploy FILE user@host` | Deploy a site as a systemd service |
| `plain get FILE` / `plain update` | Resolve project packages or update Plain itself |

Use [the VS Code extension](editors/vscode/) and `plain lsp` for highlighting, diagnostics, and completion. `plain mcp` gives agents access to checking, explaining, running, and the [Plain writing guide](AGENTS.md). See the [full command reference](SPEC.md#12-tools).

## Documentation and contributing

- [Writing guide](AGENTS.md) and [language reference](SPEC.md) cover the syntax and behavior.
- [Compiler blueprint](BLUEPRINT.md) covers the implementation and roadmap.
- Run the documentation site locally for the guide, reference, and browser playground. [Site setup](site/README.md)
- Find packages and performance comparisons in the [package registry](registry/README.md) and [benchmarks](bench/README.md).

To work on the compiler, start with [CONTRIBUTING.md](CONTRIBUTING.md). The test suite compares the Rust and Python implementations, including the intermediate representations, diagnostics, and program output.

```bash
cargo build --release --manifest-path compiler-rs/Cargo.toml
python3 -m unittest discover tests
```

## License

Choose [MIT](LICENSE-MIT) or [Apache 2.0](LICENSE-APACHE).
