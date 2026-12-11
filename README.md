<div align="center">
  <h1 style="font-size: 2.5em; font-weight: bold; margin-bottom: 8px;">
    CForge
  </h1>

[![C++ Compiler CI & Test Suite](https://github.com/NightProgrammer1/C-compiler/actions/workflows/test.yml/badge.svg)](https://github.com/NightProgrammer1/C-compiler/actions/workflows/test.yml)

</div>

## Table of Contents

---

- [About](#about)
- [Supported Language Subset](#supported-language-subset)
- [Roadmap](#roadmap)
- [Source Code Example](#source-code-example)
- [Benchmarks](#benchmarks)
- [Usage & CLI Flags](#usage-cli-flags)
- [CFG & IR Representation](#cfg-and-ir-representation)

---

### About

> **CForge** is an experimental Linux C compiler inspired by GCC. Its multi-stage pipeline includes:
>
> - **Front-End:** Tokenization (**Lexer**), Abstract Syntax Tree (**AST**) generation, and Semantic Analysis for type checking and decoration.
> - **Middle-End & Optimizations:** Constant folding , followed by Intermediate Representation (**IR**) lowering, Control Flow Graph (**CFG**) analysis, and linear-scan register allocation.
> - **Back-End:** Native x86-64 assembly generation, automated NASM compilation, and GNU linking (`ld`).

---

<br>

### Supported Language Subset

* **Data Types & Memory Model**

* **Global variables**

* **Primitives:** Core signed, unsigned & const integers (`int, short, char, long, longlong`)

  * **Pointers:** Full pointer arithmetic, pointer subtraction, and dereferencing

  * **Arrays:** Single and multi-dimensional arrays, array parameters, and pointers to arrays

* **Type aliases (`typedef`):** Lexically scoped `typedef` declarations with block/outer shadowing, `const`/`volatile` qualifier merging, and pointer/array declarators

* **Control Flow & Functions**

  * **Branching:** Conditional execution with if/else blocks and switch statements (with case and default labels and duplicate-checking validation)

  * **Iteration:** Stateful loops via `while` and `for` constructs

  * **Control Flow Modifiers:** Native `break` and `continue` statements

* **Subroutines:** Function definitions, argument passing, and automated inlining

* **Compiler Optimizations**

* **Constant Folding:** Compile-time evaluation of constant expressions to reduce runtime overhead (including `sizeof` constants)

---

### Roadmap

| Status         | Feature / Milestone                | Details                                                         |
|:-------------- |:---------------------------------- |:--------------------------------------------------------------- |
| ✅ **Done**     | Additional C Keywords              | Support for `switch`, `typedef`, and `sizeof`                   |
| ✅ **Done**     | Ternary Operator                   | Conditional `?:` expression parsing and lowering                |
| ✅ **Done**     | Type System Polish                 | Implicit type conversions (e.g., function integer return types) |
| 🧪 **Planned** | Practical Optimization & IR Polish | Dead code elimination and unreachable block cleanup             |
| 🧩 **Planned** | User-Defined Aggregates            | Implementing `struct` definitions, layout, and member access    |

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

### CFG & IR Representation

![cfg.svg](C:\Users\james\source\repos\CForge\Images\cfg.svg)

### Benchmarks

| Operation                               | Time (ms) |
| --------------------------------------- | --------- |
| Semantic Analysis                       | 0.087     |
| Constant Folding                        | 0.530     |
| Liveness Analysis & Register Allocation | 0.171     |
| Assembly Generation                     | 0.127     |
| Total Compilation Time                  | 1.874     |

---

### Usage & CLI Flags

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
