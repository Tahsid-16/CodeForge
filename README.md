# CodeForge: Multi-Language Educational Web Compiler

CodeForge is an educational web-based compiler and execution environment supporting a unified subset of **C, C++, and Java**. It implements a complete 5-stage pipeline—from lexical analysis and parsing to semantic verification, Three-Address Code (TAC) generation, and live execution via a built-in TAC interpreter—paired with an interactive browser IDE.

---

## Features & Supported Subset

- **Language Modes**: Strict **C**, **C++**, and **Java** modes plus **Auto** mode (enforcing language-specific keywords and print syntax).
- **Data Types**: `int`, `float`, `bool` (C/C++), `boolean` (Java), and `string` literals.
- **Literals**:
  - Integer (`42`), Floating-point (`3.14`), Boolean (`true`, `false`)
  - String literals (`"Hello\nWorld"`) with escape decoding (`\n`, `\t`, `\r`, `\"`, `\\`)
- **Identifiers**: Standard naming rules (`[a-zA-Z_][a-zA-Z0-9_]*`).
- **Operators**:
  - Arithmetic: `+`, `-`, `*`, `/`, `%`, unary `-` / `+` (with automatic `int`-to-`float` widening)
  - Relational: `<`, `>`, `<=`, `>=`, `==`, `!=` (including string equality `==` / `!=`)
  - Logical: `&&`, `||`, `!`
- **Statements & Control Flow**:
  - Variable declarations and assignments (`int x = 10;`, `x = x + 1;`)
  - Branching (`if`, `if-else`)
  - Loops (`while`, `for`)
  - Output statements (`print(...)`, `printf(...)`, `cout << ...`, `std::cout << ...`, `System.out.println(...)`)
  - Nested blocks (`{ ... }`) with lexical scoping and variable shadowing
- **Diagnostics & Runtime Guards**:
  - Line- and column-accurate lexical, syntax, and semantic error reporting (undeclared variables, duplicate declarations, type mismatches, non-boolean conditions, strict-mode violations, static divide/modulo by zero).
  - Runtime safety guards in the TAC interpreter for dynamic division/modulo by zero and infinite loops (instruction step cap).
- **Intermediate Representation & Execution**:
  - Linear Three-Address Code (TAC) using temporaries (`t0`, `t1`), scoped variable names, and label-based control flow (`L0`, `L1`).
  - Built-in `TACInterpreter` that executes valid TAC programs and captures live output.

---

## Interactive Web IDE (`src/web/`)

- **Code Editor**: Line-numbered editor with live syntax highlighting, error line markers, auto-indentation, `Ctrl+/` comment toggling, `Ctrl+Enter` compile shortcut, optional auto-run, copy, and file download.
- **Presets & History**: 6 built-in C/C++/Java demos (scoping, loops, float widening, string shadowing, semantic errors, and infinite-loop guard) plus a persistent history of the last 8 runs.
- **5-Stage Pipeline Stepper**: Visual status indicator for **Lexer → Parser → Semantics → TAC → Run**, showing counts or highlighting the exact stage where compilation stopped.
- **Inspection Panels**:
  - **Program Output**: Line-numbered output terminal (preserving blank lines and `\n` breaks) with runtime error banners.
  - **Tokens**: Searchable token stream in chip or table view with click-to-jump source highlighting.
  - **Syntax Tree (AST)**: Collapsible node tree with inferred types, scope IDs, and line hover sync.
  - **Symbol Table**: Grouped by lexical scope depth with initialization and usage badges.
  - **Three-Address Code**: Indexed instruction listing highlighting labels, branches, and I/O ops.
  - **Problems Drawer**: Clickable compile-time and runtime diagnostics linked directly to editor lines.
- **Customization**: Resizable split-pane layout and Light/Dark theme toggle.

---

## Compiler Pipeline Architecture

1. **Lexical Analyzer (Flex — `src/lexer/lexer.l`)**: Tokenizes source code, tracks line/column positions, strips comments, and decodes string escapes.
2. **Syntax Analyzer (Bison — `src/parser/parser.y`)**: Parses tokens into an Abstract Syntax Tree (AST) with operator precedence and syntax error recovery.
3. **Semantic Analyzer (`src/semantic/`, `src/symbol_table/`)**: Manages nested lexical scopes, validates types and strict language rules, resolves variable shadowing, and annotates AST nodes.
4. **TAC Code Generator (`src/codegen/tac_generator.cpp`)**: Lowers the validated AST into scoped Three-Address Code instructions.
5. **TAC Interpreter (`src/codegen/tac_interpreter.cpp`)**: Executes TAC instructions safely with step-limit and divide-by-zero guards to produce live program output.
6. **Web Interface Bridge (`src/web/server.php` & `app.js`)**: Invokes the native compiler binary with `--json` and renders all 5 pipeline stages in the browser.

### Development Tracks

| Track | Scope | Primary Files |
| :--- | :--- | :--- |
| **Track 1: Frontend & Setup** | Flex lexer, Bison grammar, core AST headers, shared types/error reporter, build system | `src/lexer/`, `src/parser/`, `src/ast/ast.h`, `src/common/`, `Makefile` |
| **Track 2: Middle-End** | Scoped symbol table, semantic & strict-mode analyzer, AST printers/JSON serializer, CLI driver | `src/symbol_table/`, `src/semantic/`, `src/ast/ast.cpp`, `src/main.cpp` |
| **Track 3: Backend, Tests & Web** | String literal lowering, TAC generator, TAC interpreter, codegen test suite, PHP bridge & Web IDE | `src/codegen/`, `tests/test_codegen.sh`, `src/web/` |

---

## Directory Structure

```text
CodeForge/
├── docs/                       # Grammar specifications, diagrams, and documentation
├── examples/                   # Demo programs (demo_c.c, demo_cpp.cpp, demo_java.java)
├── src/
│   ├── common/                 # DataType/Language enums and centralized ErrorReporter
│   ├── lexer/                  # Flex lexer specification (lexer.l)
│   ├── parser/                 # Bison grammar rules and AST construction (parser.y)
│   ├── ast/                    # AST node definitions, Visitor interface, terminal & JSON printers
│   ├── symbol_table/           # Lexical-scoped symbol table (enter/exit/lookup)
│   ├── semantic/               # Type checking, strict language mode rules, scope resolution
│   ├── codegen/                # TAC structures, TACGenerator, and TACInterpreter
│   ├── web/                    # PHP compiler bridge (server.php) and IDE (index.html, style.css, app.js)
│   └── main.cpp                # CLI driver, pipeline orchestration, and JSON output
├── tests/
│   ├── valid/                  # Valid multi-language test fixtures
│   ├── invalid/                # Lexical, syntax, semantic, and runtime guard test fixtures
│   ├── test_semantic.sh        # Automated semantic test suite (12 tests)
│   └── test_codegen.sh         # Automated TAC & execution test suite (10 tests)
├── Makefile                    # Build automation (Bison, Flex, g++)
└── README.md
```

---

## Prerequisites

- **C++ Compiler**: `g++` supporting C++17 (tested on MinGW `g++` GCC 6+ on Windows and modern GCC/Clang on Linux/macOS)
- **Lexer Generator**: `flex` (v2.6+)
- **Parser Generator**: `bison` (v3.0+)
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
4. Choose a language mode or load a preset, then click **Compile & run** (or press `Ctrl+Enter`).

---

## Running Automated Tests

CodeForge includes **22 automated end-to-end tests** covering semantic validation, strict language modes, string literals, lexical shadowing, TAC generation, JSON contracts, and runtime guards:

```bash
# Run semantic & strict-mode tests (12 tests)
bash tests/test_semantic.sh

# Run TAC generation, execution & runtime-guard tests (10 tests)
bash tests/test_codegen.sh
```

---

## Git Workflow

- Feature work is developed on dedicated branches (e.g., `feature/lexer-parser`, `feature/semantic-analyzer`, `feature/string-literals`, `feature/track3-tests-and-web`) and merged into `main` via Pull Requests.
- Before merging to `main`, verify a clean zero-warning build (`make clean && make`) and confirm all 22 tests pass across `test_semantic.sh` and `test_codegen.sh`.