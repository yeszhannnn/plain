# Contributing to Plain

Thank you for helping. Plain has one promise that every change must keep: **a sentence means exactly
one thing, and that thing does not change within an edition.**

## The quickest useful contribution

Write a sentence that sounds like normal English, see the compiler not understand it, and open an issue
with the sentence and what you meant. The vocabulary grows from these.

## How the project is built

- `plainc/` and `engc.py`: the reference compiler and interpreter, in Python. Changes start here.
- `compiler-rs/`: the `plain` command, in Rust. It must give byte-for-byte the same Core IR, LLVM IR,
  messages, `explain`, `fmt` and lock files as the reference.
- `runtime/`: the C runtime both compilers link against.
- `lexicon.json`: every phrase of the language and the keyword it means.
- `SPEC.md`: the reference. If the compilers and the spec disagree, that is a bug.
- `AGENTS.md`: how an AI agent should write Plain. Its examples are tests.

## Changing the language

1. Make the change in `plainc/` (parser, types, interpreter, LLVM) and add tests in `tests/test_engc.py`:
   what the program prints in the interpreter and in a native binary, and the errors a wrong program
   gets.
2. Make the same change in `compiler-rs/`. The `RustCompiler` tests compare both compilers on every
   example and on every program in `BAD_PROGRAMS`; add your wrong programs there.
3. Add an example to `examples/` with a `.expected` file if the feature is new, and describe it in
   `SPEC.md` (and in `AGENTS.md` if an agent would use it).
4. Run everything: `python3 -m unittest discover tests`.

A new phrase must not make any existing sentence read differently and must never be the only way to
say something ambiguous. If two readings are possible, the compiler must report both; it never picks
one.

## Editions

The meaning of words is frozen per edition (`editions/2026.json`; see SPEC section 13). Within an
edition you may add phrases that change no existing program. Changing or removing a phrase, or changing
articles, number words, contractions, symbols or currencies, belongs in the next edition.

## Style

- Messages to the programmer are plain English, say what is wrong, and when possible show how to write
  it instead.
- Keep both compilers dependency-light: Rust uses only `serde_json` and `indexmap`; Python uses only the
  standard library.

## License

By contributing you agree that your work is licensed under the MIT license and the Apache License 2.0,
as the rest of the project.
