<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset=".github/readme/plain-dark.png">
    <img src=".github/readme/plain-light.png" width="900" alt="Plain">
  </picture>
</h1>

<p align="center"><strong>A programming language written in plain English.</strong></p>

<p align="center">
  Write apps, websites, and command-line tools in English sentences.<br>
  The Plain compiler turns those sentences into native executables.
</p>

<p align="center">
  <a href="#quick-start">Quick start</a> ·
  <a href="#build-an-app">Build an app</a> ·
  <a href="#tools">Tools</a> ·
  <a href="SPEC.md">Language reference</a> ·
  <a href="CONTRIBUTING.md">Contributing</a>
</p>

## Quick start

Install Plain on **Linux or macOS** (x86‑64 or ARM64), or on **Windows x64** from Git Bash. The release includes a C compiler and garbage collector.

```bash
curl -fsSL https://raw.githubusercontent.com/yeszhannnn/plain/main/install.sh | sh
```

On **Windows x64** you can also install directly from PowerShell.

```powershell
irm https://raw.githubusercontent.com/yeszhannnn/plain/main/install.ps1 | iex
```

The Windows release runs `plain.exe` directly. See [Windows program support](SPEC.md#121-other-platforms).

Open a new terminal, then create and run your first program.

```bash
printf 'say "Hello, world".\n' > hello.eng
plain run hello.eng
```

```text
Hello, world
```

In PowerShell, create the file with `'say "Hello, world".' | Set-Content -Encoding Ascii hello.eng`, then use the same `plain run hello.eng` command.

Use `plain build hello.eng -o hello` to keep the native executable, or `plain check hello.eng` to check it without building.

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

## Build an app

Save this as `counter.eng`. Each visitor gets their own count, and a tap updates the screen.

```plain
the app is called "Counter".

on the "Home" screen
  show a heading "Counter".
  show a stat "Count" with their count.
  show a button "Add one".
that's all.

when someone taps "Add one", add 1 to their count.
```

Run `plain run counter.eng` and open [localhost:8080](http://localhost:8080). A Plain app serves HTML from a native program. Screens work in a browser and can be added to a phone’s home screen.

<p align="center">
  <a href="site/pictures/fitness-dashboard.png"><img src="site/pictures/fitness-dashboard.png" width="214" alt="Fit dashboard with the daily calorie progress ring and recent workouts"></a>
  <a href="site/pictures/fitness-add.png"><img src="site/pictures/fitness-add.png" width="214" alt="Fit workout form with fields for name, category, duration, and calories"></a>
  <a href="site/pictures/fitness-analytics.png"><img src="site/pictures/fitness-analytics.png" width="214" alt="Fit analytics screen with total workout time and time by category"></a>
</p>
<p align="center"><a href="examples/apps/fitness.eng">Fit</a> · A three-screen workout tracker written in Plain.</p>

## How Plain reads a program

- **The description is the source.** Write what a screen shows, what a tap does, or how a calculation works in the same language.
- **The compiler checks every sentence.** It infers types from use, checks links between screens and buttons, and lists the possible readings of an ambiguous sentence. For example, `say 1 plus 2 times 3.` needs brackets to choose between the two groupings.
- **The compiler uses fixed grammar rules.** `plain explain` shows how each sentence was read. The Rust compiler emits LLVM IR, and the independent Python interpreter checks the language’s behavior.

## What you can build

| Use case | Start with | What it demonstrates |
| --- | --- | --- |
| Browser app | [Fit](examples/apps/fitness.eng) or [Tip](examples/apps/tip.eng) | Screens, forms, navigation, and per-visitor state |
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
- [Package registry](registry/README.md), [benchmarks](bench/README.md), and [playground setup](site/README.md) cover their respective tools.

To work on the compiler, start with [CONTRIBUTING.md](CONTRIBUTING.md). The test suite compares the Rust and Python implementations, including the intermediate representations, diagnostics, and program output.

```bash
cargo build --release --manifest-path compiler-rs/Cargo.toml
python3 -m unittest discover tests
```

## License

Choose [MIT](LICENSE-MIT) or [Apache 2.0](LICENSE-APACHE).
