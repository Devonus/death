# DEATH

**D**eploy **E**verything **A**s **T**hin **H**ardware

A programming language for building web applications that compile to a single static binary — Ruby-like syntax, C/C++-level runtime performance, and instant deployment.

---

## What Is DEATH?

DEATH is a compiled, statically-typed language designed specifically for web applications. It takes the ergonomic feel of Ruby on Rails and compiles it down to native machine code via LLVM, producing a single self-contained executable with no runtime dependencies.

The core thesis: **move the web framework's runtime overhead (routing, templates, asset processing, autoloading) into compile-time work, leaving only a static binary at runtime.**

```
hello.dth  →  deathc  →  hello (static binary)  →  scp + ./hello
```

No `assets:precompile`. No Puma. No Nginx mandatory layer. No garbage collector. No runtime route parsing.

---

## Why DEATH?

Rails' slowness isn't just "Ruby is slow." Benchmark data shows a 5–10× gap between pure Ruby and Rails on the same machine, and Rust can be 35–100× faster than Rails depending on the endpoint. The overhead comes from deep autoloading, reflection chains, and runtime asset compilation.

DEATH attacks this directly:

| Problem    | Rails                                                     | DEATH                          |
| ---------- | --------------------------------------------------------- | ------------------------------ |
| Deployment | `assets:precompile` (minutes), multi-process coordination | Single binary, `scp` + `./app` |
| Routing    | Runtime route matching                                    | Compile-time dispatch tables   |
| Templates  | Runtime parsing                                           | Compiled into native code      |
| Assets     | Fingerprinting, compression at deploy time                | Embedded at compile time       |
| Memory     | Garbage collector pauses                                  | Arena allocation per request   |
| Runtime    | Interpreter + GC                                          | Native machine code, no GC     |

---

## Current Status: v0.1 Baseline

DEATH v0.1 is a **minimal viable compiler** that validates the core thesis. It supports:

- `route` definitions (GET only)
- `embed` for static assets (CSS, JS, images)
- Compilation to LLVM IR → native binary
- An embedded HTTP server (libmicrohttpd)
- Zero runtime IO for embedded assets

It does **not** yet support: path parameters, templates, SQL, loops, conditionals, functions, or a full type system. Those come next.

---

## Quick Start

### Prerequisites

- LLVM (with `llvm-config` on PATH)
- `clang++` (C++17)
- `libmicrohttpd` (`apt install libmicrohttpd-dev` or `brew install libmicrohttpd`)

### Build the Compiler

```bash
make deathc
```

### Write Your First DEATH Program

Create `hello.dth`:

```
embed "style.css" as "/assets/style.css"

route GET "/" do |req|
  "<h1>Hello from DEATH</h1>"
end

route GET "/users" do |req|
  "<h1>Users page</h1>"
end
```

Create `style.css`:

```css
body {
  font-family: monospace;
  background: #111;
  color: #eee;
}
```

### Compile and Run

```bash
make hello
./hello
# DEATH server listening on :8080
```

### Test It

```bash
curl http://localhost:8080/
# <h1>Hello from DEATH</h1>

curl http://localhost:8080/users
# <h1>Users page</h1>

curl http://localhost:8080/assets/style.css
# body { font-family: monospace; background: #111; color: #eee; }
```

---

## Project Structure

```
death/
├── Makefile
├── deathc.cpp          # Compiler (modified from LLVM Kaleidoscope)
├── runtime.c           # C runtime (libmicrohttpd + embedded assets)
├── hello.dth           # Example DEATH program
└── style.css           # Example static asset
```

### `deathc.cpp`

The compiler frontend. Based on the LLVM Kaleidoscope tutorial, extended with two new keywords:

- `route` — defines an HTTP route and its handler
- `embed` — embeds a file into the binary at compile time

It parses `.dth` source, generates LLVM IR, and emits a `.ll` file.

### `runtime.c`

The C runtime that compiler-generated code links against. Provides:

- `death_route()` — registers a route handler
- `death_respond()` — sends an HTTP response
- `death_start()` — starts the embedded HTTP server
- `serve_asset()` — serves embedded static assets from memory

### The Build Pipeline

```
hello.dth
    → deathc (lexer → parser → AST → LLVM IR)
    → hello.ll
    → llc → hello.o
    → clang++ + runtime.o → hello (static binary)
```

---

## How It Works

### Compile-Time Asset Embedding

When the compiler sees `embed "style.css" as "/assets/style.css"`, it:

1. Reads the file contents
2. Generates a global byte array in LLVM IR
3. The runtime serves that byte array directly from memory — zero filesystem IO

This is the same technique used by V's `$embed_file` and Go's `//go:embed`.

### Compile-Time Route Generation

When the compiler sees `route GET "/" do ... end`, it:

1. Generates a handler function in LLVM IR
2. Registers it with the runtime via a `death_route()` call
3. The runtime matches incoming requests with a simple string comparison — no regex, no runtime parsing

### Memory Management

v0.1 has no memory management beyond static globals. The planned model is **arena allocation**: each request gets an arena, all allocations during request processing come from that arena, and the entire arena is freed when the request ends. This is simple, fast, and ideal for short-lived web requests.

---

## Roadmap

### v0.2 — Path Parameters

- `/users/:id` support
- Extract `:param` values into the request object
- Handler receives a `req` struct with `param(name)`

### v0.3 — Templates

- `render "user.html", user` syntax
- Compile-time template parsing
- Generated code does string concatenation in native code

### v0.4 — Database

- SQLite integration via `-lsqlite3`
- `DB.query(sql, params)` in the runtime
- Connection pooling

### v0.5 — Language Features

- Variables and expressions
- Conditionals (`if`/`else`/`unless`)
- Loops (`while`, `each` blocks)
- Functions
- Basic type system (Int, String, Bool)

### v1.0 — Production Ready

- Arena allocation for request memory
- POST/PUT/DELETE methods
- JSON serialization
- Static file serving with MIME types
- Error handling
- Benchmarks against Rails and Go

---

## Design Principles

**1. Compile-time over runtime.** Anything that can be resolved at compile time should be. Routes, templates, assets, and type checking all happen before the binary runs.

**2. Single binary, zero dependencies.** The output is a self-contained executable. No runtime, no interpreter, no asset directory. `scp` and run.

**3. Ruby-like syntax, static semantics.** The syntax feels like Ruby, but everything is statically determinable at compile time. No runtime metaprogramming, no dynamic dispatch, no reflection.

**4. Explicit over implicit.** No magic. No autoloading. No hidden lifecycle hooks. What you write is what gets compiled.

**5. Performance is a feature.** Every design decision is evaluated against the question: does this add runtime overhead? If yes, can it be moved to compile time?

---

## Non-Goals

- **Not a general-purpose language.** DEATH is for web applications. It will never have generics, macros, or a full module system.
- **Not Rails-compatible.** The syntax is inspired by Ruby, but the semantics are fundamentally different. There will never be an ActiveRecord, a Rails console, or a migration generator.
- **Not a scripting language.** DEATH programs are compiled, not interpreted. There is no REPL, no `eval`, no dynamic code generation.
- **Not GC'd.** Memory safety comes from arena allocation, not a garbage collector.

---

## Comparison

|                 | Rails         | Go            | Rust             | DEATH         |
| --------------- | ------------- | ------------- | ---------------- | ------------- |
| Syntax          | Ruby          | Go            | Rust             | Ruby-like     |
| Compilation     | Interpreted   | Compiled      | Compiled         | Compiled      |
| Binary          | No            | Yes           | Yes              | Yes           |
| GC              | Yes           | Yes           | No               | No (arena)    |
| Asset embedding | Separate step | `//go:embed`  | `include_bytes!` | `embed`       |
| Route parsing   | Runtime       | Runtime       | Runtime          | Compile-time  |
| Deployment      | Multi-process | Single binary | Single binary    | Single binary |

---

## Contributing

DEATH is an experiment in language design. If you're interested in contributing:

1. Start with the **Roadmap** — pick a v0.2 or v0.3 item
2. Read `deathc.cpp` and `runtime.c` — the codebase is intentionally small (~500 lines total)
3. Open an issue to discuss your approach before writing code

---

## License

MIT

---

## Name

**DEATH** — **D**eploy **E**verything **A**s **T**hin **H**ardware.

The name is a deliberate statement: web deployment shouldn't require a complex, fragile, multi-process stack. It should be as simple as copying a binary and running it.

_"The old web stack is dead. Long live DEATH."_




## Quick Start

```bash
git clone https://github.com/you/death.git
cd death
./death help
```
