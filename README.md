# Plain

**Describe your web app in English, the way you’d brief a coding agent.**

Write the screens, the data they work with, and what the server does when someone clicks a button. That description is your app’s source code. Plain can render the pages, handle form submissions, store records in SQLite, and serve a JSON API from one `.eng` file.

**[Learn to write Plain](AGENTS.md)** · [See the app source](examples/apps/budget.eng) · [Install](#install) · [Run the playground](site/README.md)

Plain reads a defined set of English sentence patterns. Start with the writing guide, or give it to your coding agent. Use `plain check` to check a draft and `plain explain` to see how the compiler read it.

## A budget app with a real backend

![December Budget running in the browser. The dashboard shows ₸275,000 spent, ₸75,000 left, seven purchases, and a breakdown by category.](.github/readme/budget-dashboard.png)

The dashboard calculates totals from purchases in SQLite. Add a purchase and the overview updates. The spending list and the JSON API read the same saved records. [Mobile view](.github/readme/budget-mobile.png)

This excerpt shows how the app stores records, renders the breakdown, and exposes those records over HTTP.

```plain
a purchase has a name, a category and an amount (number).
the app keeps purchases in the database "budget.db".

on the "Overview" screen
  show a heading "December".
  show a pie chart "By category (₸)" of the amount of p by the category of p for every p in the purchases.
that's all.

the app answers "/api/purchases" with the purchases as json.
```

The complete example includes the three screens, sample data, and the rule that saves new purchases. It uses a single shared ledger so you can see a change in one browser and read it from another. [Open `budget.eng`](examples/apps/budget.eng)

### Run the demo

On Linux or macOS, install Plain below, clone the repository, and run the example from its root.

```bash
git clone https://github.com/yeszhannnn/plain.git
cd plain
plain run examples/apps/budget.eng
```

Open [localhost:8080](http://localhost:8080) and use **Add** to save a purchase. The same server exposes [the JSON records](http://localhost:8080/api/purchases) and [the OpenAPI schema](http://localhost:8080/openapi.json).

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
| Web app | [December Budget](examples/apps/budget.eng) or [Team](examples/apps/team.eng) | Screens, forms, persistence, and account roles |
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
