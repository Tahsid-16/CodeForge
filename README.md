# CodeForge: Multi-Language Educational Web Compiler

CodeForge is an educational web-based compiler and execution environment supporting a unified subset of **C, C++, and Java**. It implements a complete pipeline—lexical analysis, parsing, semantic verification, Three-Address Code (TAC) generation, and live execution via a built-in TAC interpreter—paired with an interactive browser IDE that shows every phase.

---

## Features & Supported Subset

- **Language Modes**: Strict **C**, **C++**, and **Java** modes plus **Auto** mode (enforcing language-specific keywords, headers, and I/O syntax).
- **Program Structure**:
  - Header files: `#include <stdio.h>` / `#include <iostream>` / `using namespace std;` (C/C++) and `import java.util.Scanner;` (Java). Using `printf`, `cout`, `scanf`, `cin`, `bool` or `Scanner` without the header it needs is a compile error, and unknown headers are reported.
  - A required `main` function (treated as a keyword): `int main() { ... }` in C/C++ and `public class Name { public static void main(String[] args) { ... } }` in Java.
  - `return expr;` ends the program; its value becomes the exit code shown after the output.
- **Data Types**: `int`, `float`, `bool` (C/C++), `boolean` (Java), and `string` literals.
- **Literals**:
  - Integer (`42`, range-checked against 32-bit `int`), Floating-point (`3.14`), Boolean (`true`, `false`)
  - String literals (`"Hello\nWorld"`) with escape decoding (`\n`, `\t`, `\r`, `\"`, `\\`)
- **Operators**:
  - Arithmetic: `+`, `-`, `*`, `/`, `%`, unary `-` / `+` (automatic `int`-to-`float` widening, 32-bit `int` wrap-around)
  - Relational: `<`, `>`, `<=`, `>=`, `==`, `!=` (including string equality)
  - Logical: `&&`, `||`, `!` with **short-circuit evaluation**
  - Casts: `(int) x`, `(float) n`, `(bool) n`. C and C++ also allow an implicit `float` → `int` conversion (`int z = 5 / 2.0;`) with a warning; Java reports it as a *possible lossy conversion*.
- **Statements & Control Flow**:
  - Variable declarations and assignments (`int x = 10;`, `x = x + 1;`)
  - Branching (`if`, `if-else`) and loops (`while`, `for`)
  - Output: `print(...)`, `printf(...)`, `cout << ...`, `std::cout << ...`, `System.out.println(...)`
  - `printf` with a format string, like C: `printf("%d\n", i);`, `printf("Total: %.2f\n", total);`. Supported conversions are `%d`/`%i` (int, bool), `%f`/`%lf` (float), `%s` (string) and `%%`, with flags (`-`, `+`, space, `0`), width and precision (`%5d`, `%-5d`, `%05d`, `%8.3f`). The compiler checks that the number and types of the values match the format. As in C, a line ends only where the format has `\n`, so `printf("Age: "); scanf("%d", &age);` keeps the prompt and the typed value on one line. `printf(x);` with a single value still prints it on its own line. (`%c` is not supported because CodeForge has no `char` type.)
  - Input: `scanf("%d %f", &a, &b);`, `cin >> a >> b;`, and Java `Scanner` (`sc.nextInt()`, `sc.nextFloat()`, `sc.nextBoolean()`). Like a real program, input is typed **while the program runs**, in the same terminal that shows its output: the program prints its prompt, then waits for a line from the keyboard.
  - Nested blocks (`{ ... }`) with lexical scoping and variable shadowing
- **Diagnostics**:
  - Line- and column-accurate lexical, syntax, and semantic errors with beginner-friendly wording (undeclared variables, duplicate declarations, type mismatches, missing headers, wrong `main`, `scanf` format mismatches, strict-mode violations, static divide/modulo by zero).
  - **Warnings** (compilation still succeeds): variable used before it is given a value, unused variables, variables set but never read, unreachable code after `return`, implicit `float` → `int` conversion, `void main` in C.
  - Runtime guards in the TAC interpreter for division/modulo by zero, bad or missing input, and infinite loops (instruction step cap).
- **Intermediate Representation & Execution**:
  - Linear Three-Address Code (TAC) using temporaries (`t0`, `t1`), scoped variable names (`x#1`), and label-based control flow (`L0`, `L1`).
  - Built-in `TACInterpreter` that executes TAC programs and captures live output.

---

## Interactive Web IDE (`src/web/`)

- **Code Editor**: Line-numbered editor with live syntax highlighting, error line markers, auto-indentation, `Ctrl+/` comment toggling, `Ctrl+Enter` compile shortcut, optional auto-run, copy, and file download.
- **Presets & History**: Built-in C/C++/Java demos (scoping, loops, float widening, string shadowing, input, semantic errors, and infinite-loop guard) plus a persistent history of recent runs.
- **5-Stage Pipeline Stepper**: Visual status indicator for **Lexer → Parser → Semantics → TAC → Run**, showing counts or highlighting the exact stage where compilation stopped.
- **Inspection Panels**:
  - **Program Output**: An interactive terminal. When the program reaches `scanf` / `cin` / `Scanner`, it pauses and an input line appears right after its output; type the value and press Enter to let it continue. Typed lines stay in the transcript, followed by runtime error banners or the exit code.
  - **Tokens**: Searchable token stream in chip or table view with click-to-jump source highlighting.
  - **Syntax Tree (AST)**: Collapsible node tree with inferred types, casts, scope IDs, and line hover sync.
  - **Symbol Table**: Grouped by lexical scope depth with initialization and usage badges.
  - **Three-Address Code**: Indexed instruction listing highlighting labels, branches, casts, and I/O ops.
  - **Problems Drawer**: Clickable errors, runtime stops, and warnings linked directly to editor lines.
- **Customization**: Resizable split-pane layout and Light/Dark theme toggle.

---

## Compiler Pipeline Architecture

1. **Lexical Analyzer (Flex — `src/lexer/lexer.l`)**: Tokenizes source code, tracks line/column positions, strips comments, reads `#include` lines, range-checks literals, and decodes string escapes.
2. **Syntax Analyzer (Bison — `src/parser/parser.y`)**: Parses tokens into an Abstract Syntax Tree (AST) with operator precedence, friendly syntax messages, and error recovery.
3. **Semantic Analyzer (`src/semantic/`, `src/symbol_table/`)**: Manages nested lexical scopes, checks types, headers, `main`, input and strict language rules, inserts implicit casts, and reports warnings.
4. **TAC Code Generator (`src/codegen/tac_generator.cpp`)**: Lowers the validated AST into scoped Three-Address Code (with short-circuit jumps for `&&` / `||`).
5. **TAC Interpreter (`src/codegen/tac_interpreter.cpp`)**: Executes the TAC with step-limit, divide-by-zero and input guards to produce live program output.
6. **Web Interface Bridge (`src/web/server.php` & `app.js`)**: Invokes the native compiler binary with `--json` and renders every phase in the browser. For input, the browser keeps the lines typed so far; the program runs again with them on stdin and, when it needs one more, reports `waitingForInput` so the page can ask (the program is deterministic, so every rerun replays exactly).

### Development Tracks

| Track | Scope | Primary Files |
| :--- | :--- | :--- |
| **Track 1: Frontend & Setup** | Flex lexer, Bison grammar, core AST headers, shared types/error reporter, build system | `src/lexer/`, `src/parser/`, `src/ast/ast.h`, `src/common/`, `Makefile` |
| **Track 2: Middle-End** | Scoped symbol table, semantic & strict-mode analyzer, warnings, AST printers/JSON serializer, CLI driver | `src/symbol_table/`, `src/semantic/`, `src/ast/ast.cpp`, `src/main.cpp` |
| **Track 3: Backend, Tests & Web** | TAC generator, TAC interpreter, test suites, PHP bridge & Web IDE | `src/codegen/`, `tests/`, `src/web/` |

---

## Directory Structure

```text
CodeForge/
├── docs/                       # Grammar specification and documentation
├── examples/                   # Demo programs (demo_c.c, demo_cpp.cpp, demo_java.java)
├── src/
│   ├── common/                 # DataType/Language enums and centralized ErrorReporter (errors + warnings)
│   ├── lexer/                  # Flex lexer specification (lexer.l)
│   ├── parser/                 # Bison grammar rules and AST construction (parser.y)
│   ├── ast/                    # AST node definitions, Visitor interface, terminal & JSON printers
│   ├── symbol_table/           # Lexical-scoped symbol table (enter/exit/lookup)
│   ├── semantic/               # Type checking, headers, main, input, strict modes, warnings
│   ├── codegen/                # TAC structures, TACGenerator, and TACInterpreter
│   ├── web/                    # PHP compiler bridge (server.php) and IDE (index.html, style.css, app.js)
│   └── main.cpp                # CLI driver, pipeline orchestration, and JSON output
├── tests/
│   ├── valid/                  # Programs that must compile (and run) correctly
│   ├── invalid/                # Programs that must be rejected (or stop at run time)
│   ├── test_helpers.sh         # Shared assertions used by every test script
│   ├── test_lexer.sh           # Lexer tests
│   ├── test_parser.sh          # Parser tests
│   ├── test_semantic.sh        # Semantic, strict-mode and warning tests
│   └── test_codegen.sh         # TAC, execution, input and runtime-guard tests
├── Makefile                    # Build automation (Bison, Flex, g++) and `make test`
└── README.md
```

---

## Prerequisites

- **C++ Compiler**: `g++` supporting C++17 (tested on MinGW `g++` GCC 6+ on Windows and modern GCC/Clang on Linux/macOS)
- **Lexer Generator**: `flex` (2.5.35+)
- **Parser Generator**: `bison` (2.4+)
- **Build Tool**: `make`
- **PHP** *(for the Web IDE)*: PHP 7.4+ via CLI (`php -S`) or **XAMPP**

---

## Build Instructions

Compile the compiler from the project root directory (use **Git Bash** or MSYS2 on Windows):

```bash
make
```

This generates the parser and lexer sources under `build/` and creates the native executable:
- **Linux / macOS**: `./codeforge_compiler`
- **Windows (MinGW)**: `./codeforge_compiler.exe`

To clean all build artifacts and rebuild from scratch:

```bash
make clean && make
```

---

## Usage

### Command-Line Interface (CLI)

Run the compiler on any source file with inspection and language flags:

```bash
# Run full pipeline (default / all stages)
./codeforge_compiler examples/demo_c.c --all

# Enforce a specific language mode (c | cpp | java | auto)
./codeforge_compiler --lang=java examples/demo_java.java --all

# Inspect specific compiler phases
./codeforge_compiler --tokens examples/demo_c.c
./codeforge_compiler --ast examples/demo_cpp.cpp
./codeforge_compiler --tac examples/demo_c.c
./codeforge_compiler --output examples/demo_java.java

# Run a program that reads input: it prints its prompt, then waits for you to
# type the values in this same terminal
./codeforge_compiler --output tests/valid/input_scanf.c

# Only compile (tokens, tree, TAC): the program does not run, so it asks for nothing
./codeforge_compiler --tac tests/valid/input_scanf.c

# Emit unified JSON for all phases (used by the PHP web bridge)
./codeforge_compiler --lang=cpp --json examples/demo_cpp.cpp
```

### Running the Web Interface

1. Ensure `codeforge_compiler` (or `codeforge_compiler.exe` on Windows) has been built with `make`.
2. Start a local PHP server pointing at `src/web`:
   ```bash
   php -S localhost:8000 -t src/web
   ```
   *Windows (XAMPP without PHP in `PATH`):*
   ```bash
   /c/xampp/php/php.exe -S localhost:8000 -t src/web
   ```
3. Open **`http://localhost:8000`** in your browser.
4. Choose a language mode or load a preset, then click **Compile & run** (or press `Ctrl+Enter`). If the program reads input, type it in the output terminal when the program asks.

---

## Running Automated Tests

CodeForge includes **83 automated end-to-end tests** covering every phase: tokens and literal limits, grammar and syntax errors, headers, `main`, input, `printf` formats, casts, warnings, strict language modes, TAC generation, short-circuit evaluation, interactive input, JSON contracts, and runtime guards.

```bash
# Run every suite (lexer, parser, semantic, codegen)
make test

# Or run one suite at a time
bash tests/test_lexer.sh
bash tests/test_parser.sh
bash tests/test_semantic.sh
bash tests/test_codegen.sh
```

---

## Git Workflow

- Feature work is developed on dedicated branches (e.g., `feature/lexer-parser`, `feature/semantic-analyzer`, `feature/string-literals`, `feature/track3-tests-and-web`) and merged into `main` via Pull Requests.
- Before merging to `main`, verify a clean zero-warning build (`make clean && make`) and confirm `make test` passes.
