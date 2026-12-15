# How to Run the Generic Compiler Project (Phase 1 & Phase 2)

This guide provides step-by-step instructions to build, test, and run both **Phase 1 (Lexical Analyzer Generator)** and **Phase 2 (LL(1) Parser Generator)** on Windows (PowerShell or Command Prompt).

---

## Option 1: Quick Run (One Command)

From the project root directory (`D:\Github\Generic-Compiler`), run:

```powershell
.\run_all.ps1
```

This automated script will:
1. Configure and build the project using CMake.
2. Run all 9 automated test suites (`test_step0`–`test_step4`, `test_grammar_reader`, `test_first_follow`, `test_parser`, `test_transform`).
3. Run both `lexer_generator.exe` (Phase 1) and `compiler.exe` (integrated Phase 1 + Phase 2 CLI).
4. Run the Flex bonus tool and copy generated outputs into `docs/`.
5. Generate `docs/Project_Report.pdf`.

---

## Option 2: Step-by-Step Manual Commands

> **Tip:** Always run commands from the **project root** (`D:\Github\Generic-Compiler`) so executables read your live files inside `tests/` directly without needing a rebuild after editing `.txt` or `.java` test files.

### Step 1: Build the Project with CMake
```powershell
cd D:\Github\Generic-Compiler
cmake -B build -G "MinGW Makefiles"
cmake --build build
```

This compiles:
* `build/compiler.exe`: **Integrated Phase 1 + Phase 2 Compiler CLI**.
* `build/lexer_generator.exe`: Phase 1 standalone Lexical Analyzer Generator CLI.
* **Phase 2 Test Suites**: `test_grammar_reader.exe`, `test_first_follow.exe`, `test_parser.exe`, `test_transform.exe`.
* **Phase 1 Test Suites**: `test_step0.exe` through `test_step4.exe`.

---

### Step 2: Run the Integrated Compiler (`compiler.exe`)

Syntax:
```powershell
.\build\compiler.exe [lexical_rules] [grammar_file] [program_file] [output_prefix] [--transform] [--lexemes]
```

Common runs from the project root:
1. **Default run** (`tests/lexical_rules.txt` + `tests/java_grammar.txt` + `tests/phase2_test_if_else.java`):
   ```powershell
   .\build\compiler.exe
   ```

2. **Test the PDF `if`-only snippet** (passes with 0 errors using `ELSE_PART`):
   ```powershell
   .\build\compiler.exe tests\lexical_rules.txt tests\java_grammar.txt tests\phase2_test_if_only.java build\if_only
   ```
   ### DISCUSSION
   ```powershell
      .\build\compiler.exe tests\lexical_rules.txt tests\java_grammar.txt tests\discussion.java build\TA
   ```

3. **Run Bonus Mode (`--transform`) on the Original Unmodified PDF Grammar** (`tests/java_grammar_raw.txt`):
   Automatically eliminates left recursion and performs left factoring before building `FIRST`/`FOLLOW` and the LL(1) table:
   ```powershell
   .\build\compiler.exe tests\lexical_rules.txt tests\java_grammar_raw.txt tests\phase2_test_if_else.java build\bonus --transform
   ```
   ### DISCUSSION
   ```powershell
   .\build\compiler.exe tests\lexical_rules.txt tests\discussion_grammer.txt tests\phase2_test_if_only.java build\TA_BONUS --transform
   ```

4. **Test Panic-Mode Error Recovery** (e.g. Phase 1 `sample_program.java` with comma-separated declaration):
   ```powershell
   .\build\compiler.exe tests\lexical_rules.txt tests\java_grammar.txt tests\sample_program.java build\recovery
   ```

5. **Show actual source lexemes** (`x`, `5`) instead of terminal names (`id`, `num`) in the derivation:
   Add `--lexemes` to any command above.

**Outputs generated** (prefixed if `[output_prefix]` is provided):
* `minimal_dfa_table.txt` / `.csv`: Phase 1 minimal DFA transition table.
* `first_follow.txt`: Computed `FIRST` and `FOLLOW` sets.
* `parsing_table.txt` / `.csv`: LL(1) Predictive Parsing Table.
* `output_tokens.txt`: Recognized token stream from Phase 1.
* `derivation.txt`: Phase 2 leftmost derivation sententials.
* `transformed_grammar.txt`: Transformed LL(1) CFG (when `--transform` is enabled).

---

### Step 3: Run Individual Unit & Integration Test Suites

From `D:\Github\Generic-Compiler`:

```powershell
# Phase 2 Tests
.\build\test_grammar_reader.exe   # Part 1: GrammarReader & validation
.\build\test_first_follow.exe     # Part 2: FIRST/FOLLOW & Parsing Table
.\build\test_parser.exe           # Part 3: Predictive Parser & Panic-Mode Recovery
.\build\test_transform.exe        # Part 4 (Bonus): Left-Recursion & Left-Factoring

# Phase 1 Tests
.\build\test_step0.exe            # Rules parser & Shunting-Yard
.\build\test_step1.exe            # Thompson's NFA & Combined NFA
.\build\test_step2.exe            # Subset Construction (NFA -> DFA)
.\build\test_step3.exe            # DFA Minimization
.\build\test_step4.exe            # Runtime Lexer, Symbol Table & Error Recovery
```

---

### Step 4: Run Phase 1 Standalone Generator & Flex Bonus Tool

Run Phase 1 standalone CLI:
```powershell
cd D:\Github\Generic-Compiler
.\build\lexer_generator.exe tests\lexical_rules.txt tests\sample_program.java
```

Run Flex 2.5.4a (from inside `flex/`):
```powershell
cd D:\Github\Generic-Compiler\flex

# 1. Generate C scanner from Flex specification (creates lex.yy.c)
.\flex-2.5.4a-1-bin\bin\flex.exe lexer.l

# 2. Compile generated C scanner with GCC
gcc -O2 lex.yy.c -o flex_lexer.exe

# 3. Run scanner on sample program
.\flex_lexer.exe ..\tests\sample_program.java
```

---

## Key File Locations

| File | Purpose |
|---|---|
| [`docs/Phase2_Project_Report.pdf`](docs/Phase2_Project_Report.pdf) | Phase 2 LL(1) Parser Generator project report (PDF). |
| [`docs/Phase2_README.md`](docs/Phase2_README.md) | Phase 2 architecture, team division, and assumptions. |
| [`docs/parsing_table.txt`](docs/parsing_table.txt) | Phase 2 LL(1) Predictive Parsing Table (and `.csv`). |
| [`docs/derivation.txt`](docs/derivation.txt) | Phase 2 leftmost derivation sententials. |
| [`tests/java_grammar.txt`](tests/java_grammar.txt) | Hand-converted LL(1) Java CFG (with optional `ELSE_PART`). |
| [`tests/java_grammar_raw.txt`](tests/java_grammar_raw.txt) | Original unmodified Page 3 CFG (for `--transform` bonus). |
| [`tests/phase2_test_if_only.java`](tests/phase2_test_if_only.java) | Phase 2 test program without `else` (Page 3 snippet). |
| [`tests/phase2_test_if_else.java`](tests/phase2_test_if_else.java) | Phase 2 test program with full `if ... else`. |
| [`docs/Project_Report.pdf`](docs/Project_Report.pdf) | Phase 1 Lexical Analyzer project report (PDF). |
| [`docs/minimal_dfa_table.txt`](docs/minimal_dfa_table.txt) | Aligned ASCII transition table of the 44-state minimal DFA (and `.csv`). |
| [`tests/lexical_rules.txt`](tests/lexical_rules.txt) | Phase 1 lexical rules specification file. |
| [`tests/sample_program.java`](tests/sample_program.java) | Phase 1 sample program (multi-variable declaration + `while`). |
| [`flex/lexer.l`](flex/lexer.l) | Phase 1 Flex bonus specification file. |
