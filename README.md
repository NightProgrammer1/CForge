<div align="center">
  <h1 style="font-size: 2.5em; font-weight: bold; margin-bottom: 8px;">
    CForge
  </h1>

![Linux](https://img.shields.io/badge/OS-Linux-yellow?logo=linux&logoColor=black) [![C++](https://img.shields.io/badge/C++-%2300599C.svg?logo=c%2B%2B&logoColor=white)](#) ![GitHub last commit](https://img.shields.io/github/last-commit/NightProgrammer1/CForge) [![C++ Compiler CI & Test Suite](https://github.com/NightProgrammer1/C-compiler/actions/workflows/test.yml/badge.svg)](https://github.com/NightProgrammer1/C-compiler/actions/workflows/test.yml)

</div>

## Table of Contents

---

- [About](#about)
- [Supported Language Subset](#supported-language-subset)
- [Roadmap](#roadmap)
- [Source Code Example](#source-code-example)
- [AST Representation](#ast-representation)
- [CFG & IR Representation](#cfg-and-ir-representation)
- [Benchmarks](#benchmarks)
- [#2 Source Code Example 2](#source-code-example-2)
- [#2 CFG and IR Representation](#cfg-and-ir-representation-2)
- [Usage & CLI Flags](#usage-and-cli-flags)

---

### About

> **CForge** is an experimental Linux C compiler inspired by GCC and **Engineering a Compiler** by Keith D. Cooper and Linda Torczon. 
>
> Its multi-stage pipeline includes:
>
> - **Front-End:** Tokenization (**Lexer**), Abstract Syntax Tree (**AST**) generation, and Semantic Analysis for type checking and decoration.
> - **Middle-End & Optimizations:** Constant folding , followed by Intermediate Representation (**IR**) lowering in Static Single Assignment (**SSA**) form, Control Flow Graph (**CFG**) analysis, and linear-scan register allocation.
> - **Back-End:** Native x86-64 assembly generation, automated NASM compilation, and GNU linking (`ld`).

---

<br>

### Supported Language Subset

* ## Data Types & Memory Model

  - **Global Variables:** Support for global declarations and storage.
  - **Primitives:** Core signed, unsigned, and `const`-qualified integers (`int`, `short`, `char`, `long`, `longlong`).
  - **Pointers:** Full pointer arithmetic, pointer subtraction, and dereferencing.
  - **Arrays:** Single- and multi-dimensional arrays, array parameters, and pointers to arrays.
  - **Type Aliases (`typedef`):** Lexically scoped `typedef` declarations with block/outer shadowing, `const`/`volatile` qualifier merging, and pointer/array declarators.
  - **Structs (`Definitions, Trailing Declarations & Member Access`):** Support for named `struct` definitions, forward declarations, nested struct types, typedef struct, trailing declarators after a definition (e.g., `struct Point { int x; int y; } p1, *p2;`), and `.` / `->` member access (with whole-struct assignment/copying not yet supported).

  ## Control Flow & Functions

  - **Branching:** Conditional execution with `if`/`else` blocks and `switch` statements (including `case` and `default` labels and duplicate-checking validation).
  - **Iteration:** Stateful loops via `while` and `for` constructs.
  - **Control Flow Modifiers:** Native `break` and `continue` statements.
  - **Subroutines:** Function definitions, argument passing, and automated inlining.

  ## Compiler Optimizations

  - **Constant Folding & Propagation:** Compile-time evaluation of constant expressions (including `sizeof` constants) and propagation of known constants through block temporaries.
  - **Local Value Numbering (LVN):** Per-basic-block value numbering with canonical leader tracking, commutative expression normalization, and elimination of redundant computations and moves.
  - **Algebraic Identities & Zero Folding:** Simplification of identity and zero-producing operations (such as `x - x` and constant zero/identity operands).
  - **Local Store-to-Load Forwarding:** Forwarding constants and leader temporaries from known address value numbers to subsequent loads within a basic block, while invalidating memory forwarding across function calls.
  - **Dead-Store Analysis & Elimination:** Identifying and removing overwritten or unobservable memory stores while preserving stores that remain live, escape, or are read across basic blocks.

---

### Roadmap

| Status         | Feature / Milestone                | Details                                                                                               |
|:-------------- |:---------------------------------- |:----------------------------------------------------------------------------------------------------- |
| ✅ **Done**     | Additional C Keywords              | Support for `switch`, `typedef`, and `sizeof`                                                         |
| ✅ **Done**     | Ternary Operator                   | Conditional `?:` expression parsing and lowering                                                      |
| ✅ **Done**     | Type System Polish                 | Implicit type conversions (e.g., function integer return types)                                       |
| ✅ **Done**     | Practical Optimization & IR Polish | Dead code elimination and unreachable block cleanup                                                   |
| ✅ **Done**     | User-Defined Aggregates            | Implementing `struct` definitions, layout, and member access                                          |
| ✅ **Done**     | Address-mode folding               | Implementing address-mode folding to improve IR and Code generation(removes redundant lea addressing) |
| 🧩 **Planned** | Struct Copying                     | Implementing struct copying                                                                           |

---

### Source Code Example

````c
int add(int a, int b) {
    return a + b;
}

int main() {
    // Stack-allocated array & indexing
    int arr[2];
    arr[0] = 10;
    arr[1] = 20;

    // Function call & basic arithmetic
    int res = add(arr[0], arr[1]);

    // Conditional branching (if statement)
    if (res > 25) {
        res = res + 5;
    }

    // Expected Exit Code: (10 + 20) + 5 = 35
    return res;
}
````

### AST Representation

![demo.gif](Images/demo.gif)

---

### CFG and IR Representation

![cfg.svg](Images/with_ir_optimization_cfg.svg)

### Benchmarks

| Operation                               | Time (ms) |
| --------------------------------------- | --------- |
| Semantic Analysis                       | 0.087     |
| Constant Folding                        | 0.530     |
| Liveness Analysis & Register Allocation | 0.171     |
| Assembly Generation                     | 0.127     |
| Total Compilation Time                  | 1.874     |

---

### Source Code Example 2

```c
typedef struct Node Node;

typedef struct {
    int x;
    int y;
} Vec2;

struct Node {
    int id;
    Vec2 pos;
    Vec2 trail[2];
    Node* next;
} pool_head, * pool_tail;

int main(void) {
    struct Node a;
    struct Node b;

    a.id = 1;
    a.pos.x = 10;
    a.pos.y = 20;
    a.trail[0].x = 1;
    a.trail[0].y = 2;
    a.trail[1].x = 5;
    a.trail[1].y = 6;
    a.next = &b;

    b.id = 2;
    b.pos.x = 30;
    b.pos.y = 40;
    b.next = 0;

    pool_head.id = 0;
    pool_tail = &a;
 
    int sum = a.trail[1].x + a.next->pos.y + pool_tail->pos.x;
    return sum; // 5 + 40 + 10 = 55 
}
```

## CFG and IR Representation 2

![example2.svg](Images/example2.svg)

### Usage and CLI Flags

Compile source files directly from the command line using the `cf` binary:

```bash
# Compile a source file into an executable (.out)
cf input.c
# Compile and specify a custom output filename
cf input.c -o custom_output
# Dump CFG (.dot and .svg) with default or custom base name
cf input.c --dump-cfg || cf input.c --dump-cfg cfg_out
# Print the generated Abstract Syntax Tree (AST) and exit early
cf input.c --print-ast
# Print the generated Three-Address Code (TAC), IR Lowered Tree and exit early
cf input.c --print-tac
# Print the generated x86-64 assembly during compilation
cf input.c --print-assembly
# Print the debug information (compile speed, etc.)
cf input.c -g || cf input.c --debug
# Disable all optimizations
cf input.c -O0
```
