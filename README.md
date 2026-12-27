# Dead Field Elimination

An LLVM 18 pass that finds struct fields that are never read, with the goal of
removing them to save memory.

```c
struct Point { int x; int y; int unused; };   // unused is written, never read
```

## Status

Work in progress. The pass currently **analyzes** field usage and does not
change the IR yet.

- [x] Detect which fields are read
- [x] Skip nested structs and structs used by global variables
- [ ] Check that every use of a struct pointer is safe
- [ ] Remove unused fields and rewrite the IR
- [ ] Support globals, nested structs, arrays and `memcpy`

## Requirements

- LLVM and Clang 18
- CMake 3.16 or later, and Ninja
- GoogleTest

## Build and test

```
cmake -S . -B build -G Ninja
cmake --build build
./build/tPruneUnusedStructFields
```

## Usage

```
clang-18 -O0 -Xclang -disable-O0-optnone -S -emit-llvm input.c -o input.ll
opt-18 -passes=mem2reg -S input.ll -o input.opt.ll
opt-18 -load-pass-plugin=build/libPruneUnusedStructFields.so \
  -passes=prune-unused-struct-fields -disable-output input.opt.ll
```

## How it works

A field counts as used if it is loaded, if its address escapes, or if it is
written by a volatile store. A plain store does not count as a use. Anything
the pass does not recognize is treated as unsafe, so it may miss an
optimization but should not break a program.
