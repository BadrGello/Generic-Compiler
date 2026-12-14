# Phase 2: LL(1) Parser Generator — Team Plan, Architecture & Catches

This document outlines the requirements, shared C++ contract, **4-person work division**, and **critical catches/assumptions** for **Phase 2 (Parser Generator)** of the Alexandria University Compiler Project.

---

## 1. Phase 2 Overview & Requirements

Phase 2 builds an **LL(1) Predictive Parser Generator** in C++ that integrates directly with Phase 1's Lexical Analyzer:

1. **Read CFG Input File**: Parse rules in `# LHS = RHS` format (multi-line rules, `'quoted'` terminals, `\L` lambda, `|` alternation, `\` escapes).
2. **Bonus (Grammar Transformation)**: Automatically eliminate direct and indirect left recursion, then perform left factoring before generating the table.
3. **FIRST & FOLLOW Sets**: Compute `FIRST` (for symbols and RHS sequences) and `FOLLOW` (for all nonterminals).
4. **Predictive Parsing Table**: Build the LL(1) table, detect & report `"Grammar is NOT LL(1)"` conflicts, insert `synch` entries from `FOLLOW`, and export the table to file.
5. **Stack-Based Predictive Parser + Panic-Mode Recovery**:
   - Pull tokens dynamically from Phase 1 via `LexicalAnalyzer::getNextToken()` ([`include/LexicalAnalyzer.h`](../include/LexicalAnalyzer.h)).
   - Output the **leftmost derivation sentential forms** one per line.
   - Recover from syntax errors using **panic-mode error recovery** (`synch`, empty cell skip, terminal mismatch) and resume parsing.
6. **Testing & Deliverables**: C++ source + executables, unit tests, predictive parsing table, leftmost derivation output, assumptions, and project report.

---

## 2. Critical Catches & PDF Mismatches (Read Before Coding!)

There are several subtle contradictions in the Phase 2 PDF and between Phase 1 and Phase 2. Every team member needs to follow these agreed conventions so all modules connect cleanly:

### Catch 1: Page 2 (`LHS ::= RHS`) vs. Page 3 (`# LHS = RHS`)
* **Problem**: Page 2's format list writes `LHS ::= RHS`, while Page 3's actual input file example uses `# LHS = RHS` (and contains Word curly quotes `‘ ’`).
* **Team Rule**: Use the `# LHS = RHS` format shown on Page 3 (`tests/java_grammar_raw.txt` and `tests/java_grammar.txt`). Normalize curly quotes `‘ ’` to ASCII `'` if encountered, and **never split on an `=` inside single quotes** (like `'='` in `# ASSIGNMENT = 'id' '=' EXPRESSION ';'`).

### Catch 2: Page 2 Java CFG Is Inherently Ambiguous
* **Problem**: Page 2 includes `EXPRESSION ::= EXPRESSION INFIX_OPERATOR EXPRESSION`. Even after left-recursion elimination, `E -> E op E` has no operator precedence and is **not LL(1)** (`INFIX_OPERATOR` falls in both `FIRST(E')` and `FOLLOW(E')`).
* **Team Rule**: Use **Page 3's layered expression grammar** (`EXPRESSION -> SIMPLE_EXPRESSION -> TERM -> FACTOR`), which encodes operator precedence cleanly and becomes **100% LL(1)** after removing left recursion and left factoring.

### Catch 3: Never Use `'` (Apostrophe) in Generated Nonterminal Names
* **Problem**: Terminals are enclosed in single quotes `'id'`, `'='`. If helper nonterminals are named `TERM'` or `STATEMENT_LIST'`, a quote-scanning tokenizer will treat `'` as an unclosed terminal quote.
* **Team Rule**: Always name generated helper nonterminals with `_PRIME` (e.g., `TERM_PRIME`, `STATEMENT_LIST_PRIME`) using `Grammar::makeFreshNonTerminal()` in [`include/Grammar.h`](../include/Grammar.h).

### Catch 4: Phase 1 `Token::tokenClass` vs. Page 3 Grammar Terminals
Phase 1's [`tests/lexical_rules.txt`](../tests/lexical_rules.txt) produces token classes that differ slightly from Page 3's terminal names:

| Source Text | Phase 1 `tokenClass` | Phase 1 `attributeValue` | Page 3 Grammar Terminal |
|---|---|---|---|
| `=` | `"assign"` | `"="` | `'='` |
| `+` or `-` | `"addop"` | `"+"` or `"-"` | `'addop'` (binary) and `'+'` / `'-'` (`SIGN`) |
| `*` or `/` | `"mulop"` | `"*"` or `"/"` | `'mulop'` |
| `!=`, `>`, `<=`, etc. | `"relop"` | `"!="`, `">"`, ... | `'relop'` |
| End of file | `"EOF"` | `""` | `$` |

* **Team Rule (Member 3's Lexer Adapter)**:
  1. Map `tokenClass == "EOF"` $\to$ `"$"`.
  2. Map `tokenClass == "assign"` $\to$ `"="`.
  3. When `tokenClass == "addop"`, check `"addop"` in `ParsingTable[top][...]`; if empty (e.g., inside `SIMPLE_EXPRESSION` or `SIGN` expecting unary sign), match using `attributeValue` (`"+"` or `"-"`). This supports Page 3's grammar literally **without** modifying Phase 1's `lexical_rules.txt`.

### Catch 5: Phase 1 Sample Program vs. Page 3 Sample Program
* **Problem 1**: Phase 1's [`tests/sample_program.java`](../tests/sample_program.java) starts with `int sum , count , pass , mnt;`, whereas Page 3's `DECLARATION = PRIMITIVE_TYPE 'id' ';'` only allows **one** identifier per declaration (`int x;`).
* **Problem 2**: Page 3's sample box shows `if (x > 2) { x = 0; }` **without** an `else` clause, even though Page 3's `IF` rule requires `'else' '{' STATEMENT '}'`!
* **Team Rule**:
  - Keep the exact original Page 3 rules untouched in `tests/java_grammar_raw.txt` (strict `if ... else`, used for testing the Bonus transformer).
  - In `tests/java_grammar.txt` (the LL(1) grammar), `IF` uses optional `ELSE_PART = 'else' '{' STATEMENT '}' | \L` — still **100% LL(1)** because braces `'{' STATEMENT '}'` ensure `'else'` never enters `FOLLOW(ELSE_PART)`.
  - Test **both** [`tests/phase2_test_if_only.java`](../tests/phase2_test_if_only.java) (Page 3's exact snippet without `else`) and [`tests/phase2_test_if_else.java`](../tests/phase2_test_if_else.java) (full `if ... else`), plus Phase 1's `sample_program.java` (demonstrating panic-mode recovery on `, count , ...`).

### Catch 6: Page 4 Report Requirements Typo
* Page 4 items `c.` and `d.` accidentally still say *"minimal DFA transition table"* and *"stream of tokens"* (copied from Phase 1). For Phase 2, these mean:
  - **c.** The resultant **LL(1) Predictive Parsing Table**.
  - **d.** The resultant **Leftmost Derivation Sententials** (plus error recovery output).

---

## 3. Shared Interface (`include/Grammar.h`)

All 4 members share [`include/Grammar.h`](../include/Grammar.h) (already created, using `using namespace std;` consistent with Phase 1):

* `Symbol`: represents `TERMINAL`, `NON_TERMINAL`, `LAMBDA` (`\L`), or `END_MARKER` (`$`).
* `Production`: `{ string lhs; vector<Symbol> rhs; }` (epsilon productions use `{ Symbol::lambda() }`).
* `Grammar`: `{ startSymbol, nonTerminalsOrder, nonTerminals, terminals, productions }` + `addProduction()` & `makeFreshNonTerminal()`.
* `TableEntry` & `ParsingTable`: `{ EMPTY, PRODUCTION, SYNCH }`, `isLL1`, `conflicts`, `cells[nonTerminal][terminal]`.

Because every module only depends on `include/Grammar.h` (plus `include/LexicalAnalyzer.h` for Member 3), **all 4 members can develop and test in parallel from Day 1**.

---

## 4. 4-Person Work Division & Module Details

```
[Member 1: GrammarReader] ──► [Member 4 (Bonus): GrammarTransform]
                                         │
                                         ▼
                           [Member 2: FirstFollow + TableBuilder]
                                         │
                                         ▼
[Phase 1 Lexer] ──────────► [Member 3: Parser Driver + Panic Recovery]
                                         │
                                         ▼
                           [Member 4: main.cpp CLI + CMake + Report]
```

---

### Member 1 — Grammar Input & Static LL(1) Java Grammar

| Item | Details |
|---|---|
| **Code Files** | `include/GrammarReader.h`, `src/GrammarReader.cpp` |
| **Static Grammar** | `tests/java_grammar.txt` (hand-converted LL(1)), `tests/java_grammar_raw.txt` (raw Page 3) |
| **Test Target** | `tests/test_grammar_reader.cpp` |
| **Report Section** | Section A — Data Structures (`Symbol`, `Production`, `Grammar`, `ParsingTable`) |

#### Tasks
1. Parse `# LHS = RHS` rules spanning multiple lines (collect lines until the next `#` line or EOF).
2. Split LHS and RHS on the **first unquoted `=`**; split RHS alternatives on unquoted `|`.
3. Parse `'quoted'` tokens as `Symbol::terminal(...)`, handling escapes (`\'`, `\\`, `\|`, `'='`, etc.) and normalizing curly quotes if present.
4. Parse `\L` as `Symbol::lambda()` and bare identifiers as `Symbol::nonTerminal(...)`.
5. Set `grammar.startSymbol` to the **first rule's LHS**.
6. Validate input grammar and report clear errors for:
   - Unclosed single quote `'...`
   - Empty rule RHS or empty alternative (`A = B |`)
   - Undefined nonterminals referenced on an RHS (no rule defines them as an LHS)

#### Catch-Ups & Assumptions (Member 1)
* Remember to ignore any `=` or `|` **inside single quotes** (e.g., `'='` in `ASSIGNMENT`).
* Use `makeFreshNonTerminal()` (`_PRIME`) in `tests/java_grammar.txt`—never `'` inside nonterminal names.
* `tests/java_grammar.txt` is already written so Members 2 & 3 can test immediately without waiting for the Bonus.

---

### Member 2 — `FIRST` / `FOLLOW` Sets & Predictive Parsing Table

| Item | Details |
|---|---|
| **Code Files** | `include/FirstFollow.h`, `src/FirstFollow.cpp`, `include/TableBuilder.h`, `src/TableBuilder.cpp` |
| **Test Target** | `tests/test_first_follow.cpp` |
| **Report Section** | Section B (`FIRST`/`FOLLOW` & Table Algorithms) + Section C (Resultant Parsing Table) |

#### Tasks
1. **`FirstFollow.cpp`**:
   - Compute `FIRST(X)` for every terminal (`{X}`) and nonterminal in a fixed-point loop.
   - Implement **`firstOfSequence(const vector<Symbol>& seq)`** — handles `Y_1 Y_2 ... Y_k`: adds `FIRST(Y_i) \ {\L}` sequentially and stops at the first `Y_i` not containing `\L`; includes `\L` only if **all** `Y_i` are nullable.
   - Compute `FOLLOW(A)` in a fixed-point loop:
     - Put `$` in `FOLLOW(startSymbol)`.
     - For $A \to \alpha B \beta$: add `FIRST(\beta) \ {\L}` to `FOLLOW(B)`.
     - If $\beta$ is empty or $\lambda \in \text{FIRST}(\beta)$: add `FOLLOW(A)` to `FOLLOW(B)`.
2. **`TableBuilder.cpp`**:
   - Initialize columns with all terminals in `grammar.terminals` plus `"$"`.
   - For each production $A \to \alpha$:
     - For each terminal $a \in \text{FIRST}(\alpha) \setminus \{\lambda\}$, insert $A \to \alpha$ into `table.cells[A][a]`.
     - If $\lambda \in \text{FIRST}(\alpha)$, for each $b \in \text{FOLLOW}(A)$, insert $A \to \alpha$ into `table.cells[A][b]`.
   - **Conflict Detection**: Before writing a production into `cells[A][t]`, check if `cells[A][t].isProduction()` already holds a **different** production. If so, set `table.isLL1 = false` and append a clear conflict message naming `[A, t]` and both rules.
   - **`synch` Entries**: **After** all productions are placed, for every nonterminal $A$ and every $b \in \text{FOLLOW}(A)$, if `cells[A][b].isEmpty()`, set it to `TableEntry::synchEntry()`.
3. **Table Exporter**: Save the table to `.txt` (fixed-width readable grid) and `.csv` formats.
4. **Tests (`test_first_follow.cpp`)**:
   - Classic textbook expression grammar (`E -> T E'`, `E' -> + T E' | \L`, `T -> F T'`, `T' -> * F T' | \L`, `F -> ( E ) | id`) verified against textbook sets.
   - An ambiguous / non-LL(1) grammar (e.g., dangling `else`) asserting `table.isLL1 == false` and conflict reporting.

#### Catch-Ups & Assumptions (Member 2)
* **CRITICAL**: Never overwrite an existing production with `SYNCH`! Add `SYNCH` **only** to still-empty cells in `FOLLOW(A)`.
* Be careful not to accidentally add `\L` as a column in `ParsingTable::terminals` (only real terminals + `$`).

---

### Member 3 — Predictive Parser Driver, Panic-Mode Recovery & Lexer Integration

| Item | Details |
|---|---|
| **Code Files** | `include/Parser.h`, `src/Parser.cpp` |
| **Test Target** | `tests/test_parser.cpp` |
| **Report Section** | Section B (Parsing & Panic-Mode Recovery) + Section D (Leftmost Derivation Output) |

#### Tasks
1. **Lexer Adapter**:
   - Call `LexicalAnalyzer::getNextToken()` ([`include/LexicalAnalyzer.h`](../include/LexicalAnalyzer.h#L31)) to pull the next `Token`.
   - Convert `Token` to terminal lookup strings:
     - `"EOF"` $\to$ `"$"`
     - `"assign"` $\to$ `"="`
     - `"addop"` $\to$ check `"addop"` first; if cell is empty or stack top expects `'+'`/`'-'`, use `attributeValue` (`"+"` or `"-"`).
2. **Stack-Based Predictive Parser + Leftmost Derivation Tracking**:
   - Push `Symbol::endMarker()` (`$`), then `Symbol::nonTerminal(startSymbol)`.
   - Track `vector<string> matchedPrefix` alongside the parsing stack so you can reconstruct the exact sentential form `[matchedPrefix] + [stack top .. bottom excluding $]` at any step!
   - Print `startSymbol` at the start, and every time a nonterminal `A` expands via `A -> alpha`, replace `A` on the stack (push `alpha` in reverse, or nothing for `\L`) and emit the full sentential form one line per step.
   - On terminal match (`top == lookahead`), pop `top`, append `top.name` to `matchedPrefix`, and advance to `getNextToken()`.
3. **Panic-Mode Error Recovery**:
   - **Case 1 — Terminal Mismatch** (`top` is terminal `t != lookahead`):
     - Print error: `Syntax Error (line L, col C): Missing 't' (inserted), found 'lookahead'`.
     - Action: Pop `t` from stack; do **not** advance input.
   - **Case 2 — Empty Table Cell** (`Table[A][lookahead]` is `EMPTY`):
     - **EOF Guard**: If `lookahead == "$"`, cannot skip input—report unexpected EOF and **pop `A`** to avoid an infinite loop!
     - Otherwise report: `Syntax Error (line L, col C): Unexpected 'lookahead' while parsing A (skipped)` and advance input (`getNextToken()`).
   - **Case 3 — `SYNCH` Table Cell** (`Table[A][lookahead]` is `SYNCH`):
     - Report: `Syntax Error (line L, col C): Unexpected 'lookahead' while parsing A (popping A)`.
     - Action: Pop `A` from stack; keep `lookahead`.
4. **Tests (`test_parser.cpp`)**:
   - Clean Page 3 test program (`int x; x = 5; if (x > 2) { x = 0; } else { x = 1; }`) verifying 0 errors + full leftmost derivation.
   - 3 error programs (e.g., missing `;`, extra token in expression `x = 5 + * 2;`, missing `else` / unexpected EOF) verifying recovery resumes and terminates cleanly.

#### Catch-Ups & Assumptions (Member 3)
* **Always guard `lookahead == "$"`** inside Case 2 (Empty Cell) by popping `A` instead of calling `getNextToken()` endlessly!
* During Day 1–3 before Member 2 finishes, construct a tiny 3-row hardcoded `ParsingTable` directly in `test_parser.cpp` so you aren't blocked.

---

### Member 4 — Bonus (`GrammarTransform`), End-to-End Integration & Report

| Item | Details |
|---|---|
| **Code Files** | `include/GrammarTransform.h`, `src/GrammarTransform.cpp`, `src/main.cpp` (integrated CLI), `CMakeLists.txt` |
| **Test Target** | `tests/test_transform.cpp` |
| **Report Section** | Bonus Algorithms, Section E (Assumptions & Justifications), Final PDF Merge |

#### Tasks
1. **Bonus — `GrammarTransform.cpp`**:
   - **Step 1: Eliminate Indirect & Direct Left Recursion** (Algorithm 4.19):
     - Order nonterminals $A_1, A_2, \dots, A_n$ keeping `startSymbol` as $A_1$.
     - For $i = 1 \dots n$:
       - For $j = 1 \dots i-1$: replace every $A_i \to A_j \gamma$ with $A_i \to \delta_1 \gamma \mid \dots \mid \delta_k \gamma$ for all productions $A_j \to \delta_m$.
       - Group $A_i$'s productions into left-recursive ($A_i \to A_i \alpha$) and non-left-recursive ($A_i \to \beta$).
       - If any $\alpha$ exists, allocate `A_prime = grammar.makeFreshNonTerminal(A_i)`:
         - $A_i \to \beta_1 A\_prime \mid \dots$ (if $\beta_m = \lambda$, just emit $A\_prime$).
         - $A\_prime \to \alpha_1 A\_prime \mid \dots \mid \lambda$.
   - **Step 2: Left Factoring** (Algorithm 4.21):
     - Repeat until no nonterminal has $\ge 2$ productions sharing a non-empty common prefix:
       - Find the **longest common prefix** $\alpha$ shared by 2+ productions of $A$.
       - Create `A_prime = grammar.makeFreshNonTerminal(A)`.
       - Replace the matching productions with $A \to \alpha A\_prime$ (keeping non-matching ones intact).
       - Add $A\_prime \to \beta_m$ for each remainder (empty remainder becomes `\L`).
2. **CLI Integration (`src/main.cpp` + `CMakeLists.txt`)**:
   - Wire Phase 1 + Phase 2 end-to-end:
     ```powershell
     .\build\compiler.exe tests\lexical_rules.txt tests\java_grammar_raw.txt tests\sample_program.java
     ```
   - Pipeline: `RuleParser` $\to$ `NFABuilder` $\to$ `DFABuilder` $\to$ `DFAMinimizer` $\to$ `LexicalAnalyzer` & `GrammarReader` $\to$ `GrammarTransform` $\to$ `FirstFollow` $\to$ `TableBuilder` $\to$ `Parser`.
   - Emit predictive parsing table (`.txt` / `.csv`) and leftmost derivation file (`derivation.txt`), plus Phase 1's DFA table & token outputs.
   - Add Phase 2 CMake targets (`test_grammar_reader`, `test_first_follow`, `test_parser`, `test_transform`, `compiler`).
3. **Tests (`test_transform.cpp`)**:
   - Direct left recursion (`A -> A a | b`).
   - Indirect left recursion (`S -> A a | b`, `A -> S d | c`).
   - Left factoring (`S -> i E t S | i E t S e S | a`).
   - End-to-end test: feed `tests/java_grammar_raw.txt` into `GrammarTransform` and verify `TableBuilder` reports **LL(1) with 0 conflicts**!

#### Catch-Ups & Assumptions (Member 4)
* **Order matters**: Always run Left Recursion Elimination **before** Left Factoring.
* Handle `\L` carefully when concatenating $\delta \gamma$ or $\beta A'$ so spurious `\L` tokens aren't left in the middle of an RHS (only emit `\L` when the entire RHS is empty).
* Remember to register every newly created `A_PRIME` nonterminal in `nonTerminalsOrder` / `nonTerminals`.

---

## 5. Coding Conventions & Git Workflow

* **Language Standard**: C++17 (`using namespace std;` consistent across all headers/sources).
* **Parallel Testing**: Members 2, 3, and 4 can construct tiny test `Grammar` / `ParsingTable` structs directly using [`include/Grammar.h`](../include/Grammar.h) helpers without waiting for upstream modules.
* **Branching**: Work on feature branches (`feature/grammar-reader`, `feature/first-follow`, `feature/parser-driver`, `feature/transform-cli`) and merge cleanly into `main`.
