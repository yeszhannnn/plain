// Run a Plain program built with "--target wasm" in Node.js (22 or newer):
//   node tools/run-wasm.mjs program.wasm [arguments...]
// It sees the current folder as its files. Any WASI runtime works too: wasmtime, wasmer.
import { WASI } from "node:wasi";
import { readFileSync } from "node:fs";

const [file, ...args] = process.argv.slice(2);
const wasi = new WASI({ version: "preview1", args: [file, ...args], env: process.env, preopens: { ".": "." },
                        returnOnExit: true });
const module = await WebAssembly.compile(readFileSync(file));
const instance = await WebAssembly.instantiate(module, wasi.getImportObject());
process.exitCode = wasi.start(instance);
