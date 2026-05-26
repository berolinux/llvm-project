# HLC — Haskell LLVM Compiler

HLC is an LLVM frontend for the Haskell programming language, structured as
an LLVM sub-project alongside Clang and Flang.

It compiles a substantial subset of Haskell 2010 to native code via LLVM IR.

## Features

- Algebraic data types with pattern matching
- Hindley-Milner type inference
- Multi-equation function definitions with guards
- Lambda expressions and higher-order functions
- Let/where bindings
- Do notation for IO
- Haskell layout (offside) rule
- String, Int, Double, Char, Bool, lists, tuples

## Usage

```sh
hlc hello.hs -o hello    # compile and link
hlc -S hello.hs          # emit LLVM IR
hlc --check hello.hs     # type-check only
```

See [docs/HLC.md](docs/HLC.md) for full documentation, build instructions,
test results, and performance data.