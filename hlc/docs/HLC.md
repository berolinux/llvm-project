# HLC — LLVM Haskell Compiler

HLC is a Haskell frontend for the LLVM compiler infrastructure. It compiles a
substantial subset of Haskell 2010 (with common GHC extensions) directly to
native code via LLVM IR.

## Quick Start

```sh
# Compile a Haskell program
hlc hello.hs -o hello
./hello

# Emit LLVM IR
hlc -S hello.hs

# Compile to object file only (no linking)
hlc -c hello.hs

# Parse and dump the AST
hlc --parse-only hello.hs

# Type-check only
hlc --check hello.hs

# Dump the token stream
hlc --dump-tokens hello.hs
```

## Building from Source

HLC is structured as an LLVM sub-project under `hlc/`.

### Standalone build (quick)

```sh
cd llvm-project

# 1. Build the runtime library.
clang -O2 -c hlc/runtime/gc.c    -I hlc/runtime -o /tmp/gc.o
clang -O2 -c hlc/runtime/hlc_rts.c -I hlc/runtime -o /tmp/hlc_rts.o
ar rcs /tmp/libhlc_rts.a /tmp/hlc_rts.o /tmp/gc.o

# 2. Build the compiler.
clang++ -std=c++17 -O2 -I hlc/include \
  $(llvm-config --cxxflags) \
  hlc/lib/Basic/Diagnostic.cpp \
  hlc/lib/Basic/SourceLocation.cpp \
  hlc/lib/Lex/Lexer.cpp \
  hlc/lib/Lex/Layout.cpp \
  hlc/lib/AST/AST.cpp \
  hlc/lib/AST/Type.cpp \
  hlc/lib/Parse/Parser.cpp \
  hlc/lib/Sema/Sema.cpp \
  hlc/lib/CodeGen/CodeGen.cpp \
  hlc/tools/hlc/hlc.cpp \
  $(llvm-config --ldflags --libs core native passes) \
  -lpthread -ldl -lm -o /tmp/hlc

# 3. Tell the compiler where the runtime lives.
export HLC_RTS_PATH=/tmp/libhlc_rts.a
```

### CMake build (integrated with LLVM)

```sh
cmake -G Ninja \
  -DLLVM_ENABLE_PROJECTS="hlc" \
  -DCMAKE_BUILD_TYPE=Release \
  ../llvm-project/llvm
ninja hlc
```

## Supported Language Features

### Haskell 2010 Core

| Feature                  | Status |
|--------------------------|--------|
| Module header            | ✅      |
| Import declarations      | Parsed (no module system) |
| Algebraic data types     | ✅      |
| Newtype declarations     | ✅      |
| Type aliases             | Parsed |
| Function bindings        | ✅      |
| Pattern matching         | ✅      |
| Multi-equation functions | ✅      |
| Guards                   | ✅      |
| Where clauses            | ✅      |
| Let expressions          | ✅      |
| Lambda expressions       | ✅      |
| If-then-else             | ✅      |
| Case expressions         | ✅      |
| Do notation              | ✅      |
| List literals            | ✅      |
| List comprehensions      | Parsed |
| Arithmetic sequences     | Parsed |
| Tuple expressions        | ✅      |
| String literals          | ✅      |
| Char literals            | ✅      |
| Integer literals         | ✅      |
| Float literals           | ✅      |
| Operator sections        | ✅      |
| Infix operators          | ✅      |
| Backtick operators       | ✅      |
| Fixity declarations      | Parsed |
| Type signatures          | ✅      |
| Type classes             | Parsed (no dispatch) |
| Instance declarations    | Parsed |
| Deriving                 | Parsed |
| Wildcard patterns        | ✅      |
| As-patterns              | ✅      |
| Negative literal patterns| ✅      |
| Layout rule (offside)    | ✅      |

### GHC Extensions

| Extension                    | Status |
|------------------------------|--------|
| MultiParamTypeClasses        | Parsed |
| FlexibleInstances            | Parsed |
| FlexibleContexts             | Parsed |
| ScopedTypeVariables          | Parsed |
| ExplicitForAll               | ✅      |
| PatternSynonyms              | Parsed |
| TypeFamilies                 | Parsed |
| RoleAnnotations              | Parsed |
| ImportQualifiedPost          | ✅      |

### Built-in Functions

The following Prelude functions are available without import:

**I/O:**
`putStrLn`, `putStr`, `print`, `getLine`, `return`, `error`

**Numeric:**
`+`, `-`, `*`, `div`, `mod`, `rem`, `quot`, `negate`, `abs`, `signum`

**Comparison:**
`==`, `/=`, `<`, `>`, `<=`, `>=`

**Boolean:**
`&&`, `||`, `not`, `otherwise`

**List:**
`head`, `tail`, `null`, `length`, `map`, `filter`, `foldl`, `foldr`,
`++`, `:`, `concat`

**String:**
`show` (for Int), string concatenation (`++`)

**Higher-order:**
`id`, `const`, `flip`, `.`, `$`, `>>`, `>>=`

## Architecture

```
Source (.hs)
    │
    ▼
┌─────────┐
│  Lexer   │  hlc/lib/Lex/Lexer.cpp
└────┬────┘  Tokenises Haskell source with comment/string handling.
     │
     ▼
┌─────────┐
│ Layout   │  hlc/lib/Lex/Layout.cpp
└────┬────┘  Inserts virtual {, }, ; tokens per the offside rule.
     │
     ▼
┌─────────┐
│ Parser   │  hlc/lib/Parse/Parser.cpp
└────┬────┘  Recursive-descent parser producing an AST.
     │
     ▼
┌─────────┐
│  Sema    │  hlc/lib/Sema/Sema.cpp
└────┬────┘  Hindley-Milner type inference (Algorithm W).
     │
     ▼
┌─────────┐
│ CodeGen  │  hlc/lib/CodeGen/CodeGen.cpp
└────┬────┘  Lowers the AST to LLVM IR (boxed representation).
     │
     ▼
┌─────────┐
│  LLVM    │  Object code emission via TargetMachine.
└────┬────┘
     │
     ▼
┌─────────┐
│ Linker   │  System linker (cc) + hlc runtime library.
└─────────┘
```

### Data Representation

All Haskell values are heap-allocated and represented uniformly as `i8*`
(opaque pointers). Every heap object starts with a 64-bit tag word:

```
┌─────────────┬──────────┬──────────┬─────────┐
│  tag (i64)  │ field 0  │ field 1  │   ...   │
└─────────────┴──────────┴──────────┴─────────┘
```

- **Boxed Int:**  `[tag=0 | i64 value]` — 16 bytes
- **Constructor:** `[tag=N | field₀ | field₁ | ...]` where N is the
  constructor index within its data type
- **List cons:**  `[tag=1 | head | tail]` — 24 bytes
- **List nil:**   `[tag=0]` — 8 bytes
- **String:**     Raw C string pointer (managed by GC arena)

### Runtime System

The runtime (`hlc/runtime/`) provides:

- **Arena allocator** (`gc.c`): Bump-pointer allocation from large arenas
  (256 MiB initial). New arenas are chained when the current one fills.
  All memory is freed at shutdown.
- **I/O primitives** (`hlc_rts.c`): `putStrLn`, `putStr`, `print`,
  string allocation and manipulation.

## Limitations

- **No module system**: Import declarations are parsed but ignored. All
  code must be in a single file.
- **No type class dispatch**: Type class and instance declarations are
  parsed and type-checked, but runtime dispatch is not implemented.
  Overloaded functions like `show` work only for `Int`.
- **No lazy evaluation**: All evaluation is strict (call-by-value). Thunks
  are not created.
- **No garbage collection during execution**: The arena allocator does not
  reclaim memory until program exit. Long-running programs may exhaust
  memory.
- **Integer only**: Numeric operations default to `Int` (64-bit signed).
  `Integer` (arbitrary precision) is not supported.
- **No standard library**: Only the built-in functions listed above are
  available.

## Test Results

### Feature Tests (20/20 pass)

| # | Test | Description | Result |
|---|------|-------------|--------|
| 1 | T001_hello | Hello World (putStrLn) | ✅ |
| 2 | T002_arith | Arithmetic operators (+, -, *) | ✅ |
| 3 | T003_fib | Recursive fibonacci (multi-eq pattern match) | ✅ |
| 4 | T004_fact | Factorial (literal patterns) | ✅ |
| 5 | T005_guards | Guarded equations | ✅ |
| 6 | T006_adt_nullary | Nullary ADT constructors | ✅ |
| 7 | T007_adt_fields | ADT with fields + pattern matching | ✅ |
| 8 | T008_if | If-then-else | ✅ |
| 9 | T009_lambda | Lambda expressions + higher-order call | ✅ |
| 10 | T010_let | Let expressions | ✅ |
| 11 | T011_where | Where clauses | ✅ |
| 12 | T012_do | Do-notation sequencing | ✅ |
| 13 | T013_strcat | String concatenation (++) | ✅ |
| 14 | T014_case | Case expression with ADT | ✅ |
| 15 | T015_mutual | Mutual recursion (even/odd) | ✅ |
| 16 | T016_nested_pat | Constructor patterns in single-eq functions | ✅ |
| 17 | T017_higher_order | Higher-order functions (twice) | ✅ |
| 18 | T018_show | show Int + string concatenation | ✅ |
| 19 | T019_compare | Chained comparison operators | ✅ |
| 20 | T020_bool | Boolean logic via if-then-else | ✅ |

### Performance Comparison with GHC 9.4.7

All benchmarks produce identical output. Times are wall-clock on the test
machine.

| Benchmark | hlc | GHC -O2 | Ratio | Notes |
|-----------|-----|---------|-------|-------|
| fib(35)   | 1.85 s | 0.14 s | 13× | Dominated by boxing overhead |
| fact(20)  | 0.006 s | 0.021 s | 0.3× (hlc faster) | Minimal computation; GHC RTS startup dominates |
| ack(3,10) | 2.87 s | 0.18 s | 16× | Deep recursion amplifies allocation cost |

The primary performance bottleneck is that every intermediate value is
heap-allocated (boxed). GHC's strictness analyser eliminates most boxing,
and its generational GC efficiently handles short-lived allocations. Future
work on hlc would focus on:

1. **Unboxing analysis** — keep `Int#` values in registers.
2. **LLVM optimisation passes** — run the standard -O2 pipeline on generated IR.
3. **Tail call optimisation** — eliminate stack frames for tail-recursive functions.
4. **Generational GC** — replace the arena allocator with a copying collector.

## Running the Test Suite

```sh
cd llvm-project
bash hlc/test/run_ghc_tests.sh /tmp/hlc /tmp/libhlc_rts.a
```

The script writes results to `/tmp/hlc-test-results/` including a `summary.txt`
and per-test `.stdout` / `.log` / `.diff` files.

## File Listing

```
hlc/
├── CMakeLists.txt              # Top-level CMake build
├── docs/
│   └── HLC.md                  # This document
├── include/hlc/
│   ├── AST/AST.h               # AST node definitions
│   ├── Basic/
│   │   ├── Diagnostic.h        # Diagnostic engine
│   │   ├── SourceLocation.h    # Source location tracking
│   │   └── Token.h             # Token kinds and Token struct
│   ├── CodeGen/CodeGen.h       # LLVM IR code generator
│   ├── Lex/Lexer.h             # Lexer + layout rule
│   ├── Parse/Parser.h          # Recursive descent parser
│   └── Sema/Sema.h             # Type inference engine
├── lib/
│   ├── AST/AST.cpp             # AST constructors and dump()
│   ├── AST/Type.cpp            # Type representation
│   ├── Basic/Diagnostic.cpp    # Error/warning reporting
│   ├── Basic/SourceLocation.cpp
│   ├── CodeGen/CodeGen.cpp     # LLVM IR generation (~1250 lines)
│   ├── Lex/Layout.cpp          # Haskell layout (offside) rule
│   ├── Lex/Lexer.cpp           # Tokeniser
│   ├── Parse/Parser.cpp        # Parser (~1530 lines)
│   └── Sema/Sema.cpp           # Hindley-Milner inference (~1070 lines)
├── runtime/
│   ├── CMakeLists.txt
│   ├── gc.c                    # Arena-based allocator
│   ├── gc.h
│   ├── hlc_rts.c               # Runtime I/O + string primitives
│   └── hlc_rts.h
├── test/
│   └── run_ghc_tests.sh        # Test runner script
└── tools/hlc/
    ├── CMakeLists.txt
    └── hlc.cpp                 # Compiler driver
```

## LLVM Coding Style Compliance

HLC follows LLVM coding conventions throughout:

- **Naming**: types and functions use `CamelCase`; variables use `CamelCase`
  with a leading uppercase letter for types and lowercase for locals.
- **File headers**: standard LLVM copyright block with SPDX identifier.
- **Namespaces**: all code is in `namespace hlc`, matching the pattern used
  by `clang` and `flang`.
- **LLVM APIs**: uses `llvm::IRBuilder`, `llvm::Module`,
  `llvm::legacy::PassManager`, etc. Opaque pointers (`ptr`) are used
  exclusively (no typed pointers).
- **Error handling**: `DiagnosticEngine` for user-facing errors, following
  clang's diagnostic model.
- **No exceptions**: all error paths use return values.

## License

Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
See https://llvm.org/LICENSE.txt for license information.