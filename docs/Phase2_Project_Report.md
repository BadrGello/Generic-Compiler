# Programming Languages and Compilers
## Phase 2: LL(1) Parser Generator — Project Report
**Alexandria University — Faculty of Engineering**  
**Computer and Systems Engineering Department**

---

## Table of Contents
1. [Executive Summary & System Architecture](#1-executive-summary--system-architecture)
2. [Section A: Description of Data Structures](#2-section-a-description-of-data-structures)
3. [Section B: Algorithms & Techniques Used](#3-section-b-algorithms--techniques-used)
4. [Section C: Resultant FIRST/FOLLOW Sets & LL(1) Predictive Parsing Table](#4-section-c-resultant-firstfollow-sets--ll1-predictive-parsing-table)
5. [Section D: Resultant Leftmost Derivation & Panic-Mode Error Recovery](#5-section-d-resultant-leftmost-derivation--panic-mode-error-recovery)
6. [Section E: Assumptions Made and Justifications](#6-section-e-assumptions-made-and-justifications)
7. [Section F: Bonus Task — Automatic Left Recursion Elimination & Left Factoring](#7-section-f-bonus-task--automatic-left-recursion-elimination--left-factoring)
8. [Section G: Build, Usage & Test Verification](#8-section-g-build-usage--test-verification)
9. [Section H: Console Output — Error Detection & Panic-Mode Error Handling](#9-section-h-console-output--error-detection--panic-mode-error-handling)

---

## 1. Executive Summary & System Architecture

Phase 2 implements an automatic **LL(1) Predictive Parser Generator** in C++17 that integrates directly with Phase 1's Lexical Analyzer Generator (`LexicalAnalyzer::getNextToken()`). Given a lexical specification file, a Context-Free Grammar (CFG) file, and a source program, the integrated compiler pipeline (`compiler.exe`):

1. **Builds the Minimal DFA** from lexical rules (Phase 1: `RuleParser` → `NFABuilder` → `DFABuilder` → `DFAMinimizer`).
2. **Reads & Validates the CFG** (`GrammarReader`) from `# LHS = RHS` format into a shared `Grammar` structure.
3. **(Bonus) Transforms the Grammar** (`GrammarTransform`, enabled via `--transform`) by automatically eliminating indirect/direct left recursion and performing iterative left factoring.
4. **Computes `FIRST` and `FOLLOW` Sets** (`FirstFollow`) using fixed-point iteration.
5. **Constructs the LL(1) Predictive Parsing Table** (`TableBuilder`), reporting conflicts if the grammar is not LL(1) and inserting `SYNCH` entries from `FOLLOW` sets.
6. **Drives Top-Down Predictive Parsing** (`Parser`), pulling tokens on demand via `LexicalAnalyzer::getNextToken()`, outputting the **leftmost derivation sentential forms** one per line, and recovering from syntax errors using **panic-mode error recovery**.

```text
[lexical_rules.txt] ─► RuleParser ─► NFABuilder ─► DFABuilder ─► DFAMinimizer ─► LexicalAnalyzer
                                                                                       │ getNextToken()
[java_grammar.txt]  ─► GrammarReader ─► (Bonus: GrammarTransform) ─► FirstFollow ─► TableBuilder ─► Parser
                                                                                                      │
                                              ┌───────────────────────────────────────────────────────┘
                                              ▼
                          parsing_table.{txt,csv} + derivation.txt + error recovery
```

---

## 2. Section A: Description of Data Structures

All shared Phase 2 data structures are defined in `include/Grammar.h`, with parser state types in `include/Parser.h`.

### 2.1 `SymbolType` & `Symbol` (`include/Grammar.h`)
Represents an atomic grammar element appearing on a production RHS or on the predictive parser stack:
```cpp
enum class SymbolType {
    TERMINAL,     // Quoted token from lexer, e.g. 'id', 'num', 'int', ';', '='
    NON_TERMINAL, // Grammar variable, e.g. METHOD_BODY, EXPRESSION
    LAMBDA,       // Empty string \L (epsilon)
    END_MARKER    // End-of-input marker '$'
};

struct Symbol {
    SymbolType type;
    string name;
};
```
* **Design rationale:** Separating `TERMINAL` from `NON_TERMINAL`, `LAMBDA`, and `END_MARKER` prevents ambiguity when a nonterminal and terminal share similar spellings (e.g., `IF` vs. `'if'`). Implementing `operator==` and `operator<` allows `Symbol` to be used directly in `std::set` and `std::map`.

### 2.2 `Production` (`include/Grammar.h`)
Represents a single CFG production rule alternative `LHS -> RHS[0] RHS[1] ...`:
```cpp
struct Production {
    string lhs;
    vector<Symbol> rhs;
    bool isLambda() const;
};
```
* Epsilon productions store `rhs = { Symbol::lambda() }`, enabling uniform handling during `FIRST`/`FOLLOW` computation, table generation, and stack expansion.

### 2.3 `Grammar` (`include/Grammar.h`)
Models the formal 4-tuple $G = (T, NT, S, P)$:
```cpp
struct Grammar {
    string startSymbol;                          // First rule's LHS in the grammar file
    vector<string> nonTerminalsOrder;            // Nonterminals in deterministic appearance order
    set<string> nonTerminals;                    // Fast membership lookup for defined nonterminals
    set<string> terminals;                       // All terminals (excluding \L and $)
    map<string, vector<Production>> productions; // LHS -> ordered list of alternatives
};
```
* `makeFreshNonTerminal(base)` generates collision-free helper nonterminals using the `_PRIME` naming convention (`TERM_PRIME`, `S_PRIME2`, etc.) so apostrophes (`'`) never conflict with terminal quotes.

### 2.4 `TableEntry` & `ParsingTable` (`include/Grammar.h`)
Represents the LL(1) predictive parsing table $M[A, a]$:
```cpp
struct TableEntry {
    enum class Kind { EMPTY, PRODUCTION, SYNCH };
    Kind kind = Kind::EMPTY;
    Production production;
};

struct ParsingTable {
    vector<string> nonTerminals;                 // Row headers
    vector<string> terminals;                    // Column headers (terminals + "$")
    map<string, map<string, TableEntry>> cells;  // M[NonTerminal][Terminal]
    bool isLL1 = true;                           // False if any cell has >1 production
    vector<string> conflicts;                    // Human-readable conflict descriptions
};
```

### 2.5 `ParseResult` & `ParserOptions` (`include/Parser.h`)
* **Parse stack:** `vector<Symbol>` (bottom is `$`, back is the top of the stack).
* **Matched prefix:** `vector<string>` of already-consumed terminals. At every expansion step, the current leftmost sentential form is simply `matchedPrefix + stack(top..bottom excluding $)`.
* **`ParseResult`:** `{ bool success; int errorCount; vector<string> errors; vector<string> derivation; bool aborted; }`.
* **`TokenSource`:** `function<Token()>` wrapping `LexicalAnalyzer::getNextToken()` so the parser pulls tokens strictly on demand.

---

## 3. Section B: Algorithms & Techniques Used

### 3.1 CFG File Parsing & Validation (`GrammarReader.cpp`)
1. **Input Normalization:** Strips UTF-8 BOM if present and converts Word curly quotes (`‘`, `’`) to ASCII `'`.
2. **Multi-Line Rule Grouping:** Collects lines starting with `#` as new rules and appends non-`#` continuation lines (e.g., `| IF`, `| WHILE`) to the previous rule.
3. **Quote-Aware Splitting:** Splits LHS and RHS on the first unquoted `=` and splits RHS alternatives on unquoted, unescaped `|`, ensuring literals like `'='` or `\|` are never misparsed.
4. **Validation:** Reports line-numbered errors for unclosed quotes, empty RHS or alternatives, invalid apostrophes in nonterminal names, and undefined nonterminals referenced on any RHS.

### 3.2 `FIRST` and `FOLLOW` Computation (`FirstFollow.cpp`)
* **`FIRST` sets:** Computed via fixed-point iteration until no set grows. For a sequence $Y_1 Y_2 \dots Y_k$ (`firstOfSequence`):
  * Add $\text{FIRST}(Y_i) \setminus \{\lambda\}$ sequentially.
  * Stop at the first $Y_i$ that is not nullable; add $\lambda$ only if every $Y_i$ is nullable.
* **`FOLLOW` sets:** Initialize $\text{FOLLOW}(S) = \{\$\}$, then iterate until fixed-point:
  * For every production $A \to \alpha B \beta$: add $\text{FIRST}(\beta) \setminus \{\lambda\}$ to $\text{FOLLOW}(B)$.
  * If $\beta$ is empty or $\lambda \in \text{FIRST}(\beta)$: add $\text{FOLLOW}(A)$ to $\text{FOLLOW}(B)$.

### 3.3 LL(1) Parsing Table Construction & Conflict Detection (`TableBuilder.cpp`)
1. Initialize columns with all terminals plus `$` (never `\L`).
2. For each production $A \to \alpha$:
   * For each terminal $a \in \text{FIRST}(\alpha) \setminus \{\lambda\}$, insert $A \to \alpha$ into $M[A, a]$.
   * If $\lambda \in \text{FIRST}(\alpha)$, for each $b \in \text{FOLLOW}(A)$, insert $A \to \alpha$ into $M[A, b]$.
   * **Conflict Detection:** If $M[A, t]$ already holds a different production, set `table.isLL1 = false` and record a detailed conflict message naming `[A, t]` and both rules.
3. **`SYNCH` Population:** After all productions are placed, for every nonterminal $A$ and every $b \in \text{FOLLOW}(A)$, if $M[A, b]$ is still `EMPTY`, set it to `SYNCH` (never overwriting an existing production).

### 3.4 Predictive Parsing Driver & Panic-Mode Recovery (`Parser.cpp`)
Implements table-driven top-down predictive parsing (Dragon Book Algorithm 4.31):
* Push `$` then `startSymbol`; emit `startSymbol` as line 1 of the derivation; pull first lookahead `a = nextToken()`.
* **Bottom of stack (`$`):** If `a == EOF`, accept; otherwise report unexpected trailing token and skip `a`.
* **Terminal on top (`t`):**
  * If `t` matches `a`: append `t` (or its lexeme with `--lexemes`) to `matched`, pop `t`, advance `a = nextToken()`.
  * **Panic-Mode Case 1 (Terminal Mismatch):** Report `Missing 't' (inserted), found 'a'`, pop `t`, keep `a`.
* **Nonterminal on top (`A`):**
  * If $M[A, a]$ is a production $A \to \alpha$: pop `A`, push $\alpha$ in reverse (skipping `\L`), and emit the updated sentential form.
  * **Panic-Mode Case 2 (`EMPTY` cell):** If `a == EOF`, pop `A` (EOF termination guard); otherwise report `Unexpected 'a' while parsing A (skipped)` and advance `a = nextToken()`.
  * **Panic-Mode Case 3 (`SYNCH` cell):** Report `Unexpected 'a' while parsing A (popping A)`, pop `A`, keep `a`.

---

## 4. Section C: Resultant FIRST/FOLLOW Sets & LL(1) Predictive Parsing Table

Generated from `tests/java_grammar.txt` by `compiler.exe` (also saved in `docs/first_follow.txt`, `docs/parsing_table.txt`, and `docs/parsing_table.csv`).

### 4.1 `FIRST` and `FOLLOW` Sets
```text
FIRST sets:
  FIRST(METHOD_BODY) = { float, id, if, int, while }
  FIRST(STATEMENT_LIST) = { float, id, if, int, while }
  FIRST(STATEMENT_LIST_PRIME) = { \L, float, id, if, int, while }
  FIRST(STATEMENT) = { float, id, if, int, while }
  FIRST(DECLARATION) = { float, int }
  FIRST(PRIMITIVE_TYPE) = { float, int }
  FIRST(IF) = { if }
  FIRST(ELSE_PART) = { \L, else }
  FIRST(WHILE) = { while }
  FIRST(ASSIGNMENT) = { id }
  FIRST(EXPRESSION) = { (, +, -, id, num }
  FIRST(EXPRESSION_PRIME) = { \L, relop }
  FIRST(SIMPLE_EXPRESSION) = { (, +, -, id, num }
  FIRST(SIMPLE_EXPRESSION_PRIME) = { \L, addop }
  FIRST(TERM) = { (, id, num }
  FIRST(TERM_PRIME) = { \L, mulop }
  FIRST(FACTOR) = { (, id, num }
  FIRST(SIGN) = { +, - }

FOLLOW sets:
  FOLLOW(METHOD_BODY) = { $ }
  FOLLOW(STATEMENT_LIST) = { $ }
  FOLLOW(STATEMENT_LIST_PRIME) = { $ }
  FOLLOW(STATEMENT) = { $, float, id, if, int, while, } }
  FOLLOW(DECLARATION) = { $, float, id, if, int, while, } }
  FOLLOW(PRIMITIVE_TYPE) = { id }
  FOLLOW(IF) = { $, float, id, if, int, while, } }
  FOLLOW(ELSE_PART) = { $, float, id, if, int, while, } }
  FOLLOW(WHILE) = { $, float, id, if, int, while, } }
  FOLLOW(ASSIGNMENT) = { $, float, id, if, int, while, } }
  FOLLOW(EXPRESSION) = { ), ; }
  FOLLOW(EXPRESSION_PRIME) = { ), ; }
  FOLLOW(SIMPLE_EXPRESSION) = { ), ;, relop }
  FOLLOW(SIMPLE_EXPRESSION_PRIME) = { ), ;, relop }
  FOLLOW(TERM) = { ), ;, addop, relop }
  FOLLOW(TERM_PRIME) = { ), ;, addop, relop }
  FOLLOW(FACTOR) = { ), ;, addop, mulop, relop }
  FOLLOW(SIGN) = { (, id, num }
```

### 4.2 Resultant LL(1) Predictive Parsing Table (Non-Empty Entries)
```text
Predictive Parsing Table (empty cells = error)

METHOD_BODY:
  M[METHOD_BODY, float] = METHOD_BODY -> STATEMENT_LIST
  M[METHOD_BODY, id]    = METHOD_BODY -> STATEMENT_LIST
  M[METHOD_BODY, if]    = METHOD_BODY -> STATEMENT_LIST
  M[METHOD_BODY, int]   = METHOD_BODY -> STATEMENT_LIST
  M[METHOD_BODY, while] = METHOD_BODY -> STATEMENT_LIST
  M[METHOD_BODY, $]     = SYNCH

STATEMENT_LIST:
  M[STATEMENT_LIST, float] = STATEMENT_LIST -> STATEMENT STATEMENT_LIST_PRIME
  M[STATEMENT_LIST, id]    = STATEMENT_LIST -> STATEMENT STATEMENT_LIST_PRIME
  M[STATEMENT_LIST, if]    = STATEMENT_LIST -> STATEMENT STATEMENT_LIST_PRIME
  M[STATEMENT_LIST, int]   = STATEMENT_LIST -> STATEMENT STATEMENT_LIST_PRIME
  M[STATEMENT_LIST, while] = STATEMENT_LIST -> STATEMENT STATEMENT_LIST_PRIME
  M[STATEMENT_LIST, $]     = SYNCH

STATEMENT_LIST_PRIME:
  M[STATEMENT_LIST_PRIME, float] = STATEMENT_LIST_PRIME -> STATEMENT STATEMENT_LIST_PRIME
  M[STATEMENT_LIST_PRIME, id]    = STATEMENT_LIST_PRIME -> STATEMENT STATEMENT_LIST_PRIME
  M[STATEMENT_LIST_PRIME, if]    = STATEMENT_LIST_PRIME -> STATEMENT STATEMENT_LIST_PRIME
  M[STATEMENT_LIST_PRIME, int]   = STATEMENT_LIST_PRIME -> STATEMENT STATEMENT_LIST_PRIME
  M[STATEMENT_LIST_PRIME, while] = STATEMENT_LIST_PRIME -> STATEMENT STATEMENT_LIST_PRIME
  M[STATEMENT_LIST_PRIME, $]     = STATEMENT_LIST_PRIME -> \L

STATEMENT:
  M[STATEMENT, float] = STATEMENT -> DECLARATION
  M[STATEMENT, id]    = STATEMENT -> ASSIGNMENT
  M[STATEMENT, if]    = STATEMENT -> IF
  M[STATEMENT, int]   = STATEMENT -> DECLARATION
  M[STATEMENT, while] = STATEMENT -> WHILE
  M[STATEMENT, }]     = SYNCH
  M[STATEMENT, $]     = SYNCH

DECLARATION:
  M[DECLARATION, float] = DECLARATION -> PRIMITIVE_TYPE 'id' ';'
  M[DECLARATION, int]   = DECLARATION -> PRIMITIVE_TYPE 'id' ';'
  M[DECLARATION, id | if | while | } | $] = SYNCH

PRIMITIVE_TYPE:
  M[PRIMITIVE_TYPE, float] = PRIMITIVE_TYPE -> 'float'
  M[PRIMITIVE_TYPE, int]   = PRIMITIVE_TYPE -> 'int'
  M[PRIMITIVE_TYPE, id]    = SYNCH

IF:
  M[IF, if] = IF -> 'if' '(' EXPRESSION ')' '{' STATEMENT '}' ELSE_PART
  M[IF, float | id | int | while | } | $] = SYNCH

ELSE_PART:
  M[ELSE_PART, else] = ELSE_PART -> 'else' '{' STATEMENT '}'
  M[ELSE_PART, float | id | if | int | while | } | $] = ELSE_PART -> \L

WHILE:
  M[WHILE, while] = WHILE -> 'while' '(' EXPRESSION ')' '{' STATEMENT '}'
  M[WHILE, float | id | if | int | } | $] = SYNCH

ASSIGNMENT:
  M[ASSIGNMENT, id] = ASSIGNMENT -> 'id' '=' EXPRESSION ';'
  M[ASSIGNMENT, float | if | int | while | } | $] = SYNCH

EXPRESSION:
  M[EXPRESSION, ( | + | - | id | num] = EXPRESSION -> SIMPLE_EXPRESSION EXPRESSION_PRIME
  M[EXPRESSION, ) | ;] = SYNCH

EXPRESSION_PRIME:
  M[EXPRESSION_PRIME, relop] = EXPRESSION_PRIME -> 'relop' SIMPLE_EXPRESSION
  M[EXPRESSION_PRIME, ) | ;] = EXPRESSION_PRIME -> \L

SIMPLE_EXPRESSION:
  M[SIMPLE_EXPRESSION, ( | id | num] = SIMPLE_EXPRESSION -> TERM SIMPLE_EXPRESSION_PRIME
  M[SIMPLE_EXPRESSION, + | -]        = SIMPLE_EXPRESSION -> SIGN TERM SIMPLE_EXPRESSION_PRIME
  M[SIMPLE_EXPRESSION, ) | ; | relop] = SYNCH

SIMPLE_EXPRESSION_PRIME:
  M[SIMPLE_EXPRESSION_PRIME, addop] = SIMPLE_EXPRESSION_PRIME -> 'addop' TERM SIMPLE_EXPRESSION_PRIME
  M[SIMPLE_EXPRESSION_PRIME, ) | ; | relop] = SIMPLE_EXPRESSION_PRIME -> \L

TERM:
  M[TERM, ( | id | num] = TERM -> FACTOR TERM_PRIME
  M[TERM, ) | ; | addop | relop] = SYNCH

TERM_PRIME:
  M[TERM_PRIME, mulop] = TERM_PRIME -> 'mulop' FACTOR TERM_PRIME
  M[TERM_PRIME, ) | ; | addop | relop] = TERM_PRIME -> \L

FACTOR:
  M[FACTOR, (]   = FACTOR -> '(' EXPRESSION ')'
  M[FACTOR, id]  = FACTOR -> 'id'
  M[FACTOR, num] = FACTOR -> 'num'
  M[FACTOR, ) | ; | addop | mulop | relop] = SYNCH

SIGN:
  M[SIGN, +] = SIGN -> '+'
  M[SIGN, -] = SIGN -> '-'
  M[SIGN, ( | id | num] = SYNCH

Grammar is LL(1): no conflicts.
```
*(The full 2D matrix CSV is exported to `docs/parsing_table.csv`.)*

---

## 5. Section D: Resultant Leftmost Derivation & Panic-Mode Error Recovery

### 5.1 Clean Program (`tests/phase2_test_if_else.java`)
**Input Program:**
```java
int x;
x = 5;
if (x > 2)
{
    x = 0;
}
else
{
    x = 1;
}
```
**Result:** 26 streamed tokens, 0 lexical errors, 0 syntax errors, 51 leftmost derivation sentential forms (full file saved in `docs/derivation.txt`):
```text
METHOD_BODY
STATEMENT_LIST
STATEMENT STATEMENT_LIST_PRIME
DECLARATION STATEMENT_LIST_PRIME
PRIMITIVE_TYPE id ; STATEMENT_LIST_PRIME
int id ; STATEMENT_LIST_PRIME
int id ; STATEMENT STATEMENT_LIST_PRIME
int id ; ASSIGNMENT STATEMENT_LIST_PRIME
int id ; id = EXPRESSION ; STATEMENT_LIST_PRIME
int id ; id = SIMPLE_EXPRESSION EXPRESSION_PRIME ; STATEMENT_LIST_PRIME
int id ; id = TERM SIMPLE_EXPRESSION_PRIME EXPRESSION_PRIME ; STATEMENT_LIST_PRIME
int id ; id = FACTOR TERM_PRIME SIMPLE_EXPRESSION_PRIME EXPRESSION_PRIME ; STATEMENT_LIST_PRIME
int id ; id = num TERM_PRIME SIMPLE_EXPRESSION_PRIME EXPRESSION_PRIME ; STATEMENT_LIST_PRIME
int id ; id = num SIMPLE_EXPRESSION_PRIME EXPRESSION_PRIME ; STATEMENT_LIST_PRIME
int id ; id = num EXPRESSION_PRIME ; STATEMENT_LIST_PRIME
int id ; id = num ; STATEMENT_LIST_PRIME
int id ; id = num ; STATEMENT STATEMENT_LIST_PRIME
int id ; id = num ; IF STATEMENT_LIST_PRIME
int id ; id = num ; if ( EXPRESSION ) { STATEMENT } ELSE_PART STATEMENT_LIST_PRIME
...
int id ; id = num ; if ( id relop num ) { id = num ; } ELSE_PART STATEMENT_LIST_PRIME
int id ; id = num ; if ( id relop num ) { id = num ; } else { STATEMENT } STATEMENT_LIST_PRIME
...
int id ; id = num ; if ( id relop num ) { id = num ; } else { id = num ; } STATEMENT_LIST_PRIME
int id ; id = num ; if ( id relop num ) { id = num ; } else { id = num ; }
```

### 5.2 Panic-Mode Error Recovery (`tests/sample_program.java`)
Running the Phase 1 test program `int sum , count , pass , mnt; ...` against Page 3's single-identifier `DECLARATION = PRIMITIVE_TYPE 'id' ';'` exercises panic-mode error recovery cleanly:
```text
Syntax Error (line 1, col 9): Missing ';' (inserted), found ','
Syntax Error (line 1, col 9): Unexpected ',' while parsing STATEMENT_LIST_PRIME (skipped)
Syntax Error (line 1, col 17): Missing '=' (inserted), found ','
Syntax Error (line 1, col 17): Unexpected ',' while parsing EXPRESSION (skipped)
Syntax Error (line 1, col 24): Unexpected ',' while parsing TERM_PRIME (skipped)
Syntax Error (line 1, col 26): Unexpected 'mnt' while parsing TERM_PRIME (skipped)
-> Saved 23 streamed tokens, 45 derivation sentential forms.
STATUS: PARSING COMPLETED WITH ERROR RECOVERY
```
The parser inserts missing terminals, skips unexpected tokens, resumes cleanly on `while (pass != 10) { pass = pass + 1; }`, and terminates without hanging.

---

## 6. Section E: Assumptions Made and Justifications

1. **CFG Input Format (`# LHS = RHS` vs. `LHS ::= RHS`):**
   * *Issue:* Page 2 mentions `LHS ::= RHS`, whereas Page 3's concrete input file example uses `# LHS = RHS` (with Word curly quotes `‘ ’`).
   * *Decision:* `GrammarReader` parses Page 3's `# LHS = RHS` format, normalizes UTF-8 curly quotes to ASCII `'`, and ignores `=` / `|` inside single quotes.
2. **Expression Grammar Selection (Page 3 vs. Page 2):**
   * *Issue:* Page 2's `EXPRESSION ::= EXPRESSION INFIX_OPERATOR EXPRESSION` is inherently ambiguous (no operator precedence) and cannot be LL(1) even after left-recursion elimination.
   * *Decision:* Use Page 3's stratified grammar (`EXPRESSION` → `SIMPLE_EXPRESSION` → `TERM` → `FACTOR`), which encodes precedence (`mulop` > `addop` > `relop`) and transforms into a 0-conflict LL(1) grammar.
3. **Helper Nonterminal Naming (`_PRIME` instead of `'`):**
   * *Issue:* Single quotes `'` delimit terminals in CFG files; naming helper nonterminals `TERM'` would break quote tokenization.
   * *Decision:* All generated nonterminals use `_PRIME` suffixes (`TERM_PRIME`, `S_PRIME2`) via `Grammar::makeFreshNonTerminal()`.
4. **Lexer-to-Parser Token Adapter (No Changes to Phase 1 Rules):**
   * Phase 1's `lexical_rules.txt` emits `"EOF"`, `"assign"`, and `"addop"` (for both binary `+`/`-` and unary signs).
   * `Parser` maps `"EOF"` → `"$"`, `"assign"` → `"="`, and allows `"addop"` to match either `'addop'` or its literal lexeme (`'+'` / `'-'`) when parsing `SIGN` / `SIMPLE_EXPRESSION`.
5. **Optional `else` Clause in `java_grammar.txt` vs. Strict `if ... else` in `java_grammar_raw.txt`:**
   * Page 3's sample box omits `else`, while Page 3's `IF` rule requires `else`.
   * We preserve Page 3's exact original rules untouched in `tests/java_grammar_raw.txt` (used to verify the Bonus transformer), and provide `ELSE_PART = 'else' '{' STATEMENT '}' | \L` in `tests/java_grammar.txt` (still 100% LL(1) due to braces `{ ... }`).

---

## 7. Section F: Bonus Task — Automatic Left Recursion Elimination & Left Factoring

Implemented in `include/GrammarTransform.h` and `src/GrammarTransform.cpp`, and wired into `compiler.exe` via the `--transform` flag.

### 7.1 Algorithms Implemented
1. **Indirect & Direct Left Recursion Elimination (Algorithm 4.19):**
   * Iterates over original nonterminals $A_1, \dots, A_n$ (keeping `startSymbol` first).
   * For each $j < i$, substitutes $A_j \to \delta_m$ into every production $A_i \to A_j \gamma$, concatenating RHS sequences while stripping redundant `\L` symbols.
   * Splits immediate left-recursive rules $A_i \to A_i \alpha \mid \beta$ into $A_i \to \beta A_i\_PRIME$ and $A_i\_PRIME \to \alpha A_i\_PRIME \mid \lambda$.
2. **Iterative Left Factoring (Algorithm 4.21):**
   * Runs **after** left recursion elimination.
   * Repeatedly finds the longest common prefix $\alpha$ shared by $\ge 2$ productions of a nonterminal $A$, factors them into $A \to \alpha A\_PRIME$ with remainders in $A\_PRIME$ (empty remainder becomes `\L`), and repeats until no common prefixes remain.

### 7.2 Automatic Transformation of `tests/java_grammar_raw.txt`
* **Before `--transform`:** 13 nonterminals, **NOT LL(1) (18 conflicts)**.
* **After `--transform`:** 17 nonterminals, **LL(1) with 0 conflicts** (`docs/transformed_grammar.txt`):
```text
# METHOD_BODY = STATEMENT_LIST
# STATEMENT_LIST = STATEMENT STATEMENT_LIST_PRIME
# STATEMENT = DECLARATION | IF | WHILE | ASSIGNMENT
# DECLARATION = PRIMITIVE_TYPE 'id' ';'
# PRIMITIVE_TYPE = 'int' | 'float'
# IF = 'if' '(' EXPRESSION ')' '{' STATEMENT '}' 'else' '{' STATEMENT '}'
# WHILE = 'while' '(' EXPRESSION ')' '{' STATEMENT '}'
# ASSIGNMENT = 'id' '=' EXPRESSION ';'
# EXPRESSION = SIMPLE_EXPRESSION EXPRESSION_PRIME
# SIMPLE_EXPRESSION = TERM SIMPLE_EXPRESSION_PRIME | SIGN TERM SIMPLE_EXPRESSION_PRIME
# TERM = FACTOR TERM_PRIME
# FACTOR = 'id' | 'num' | '(' EXPRESSION ')'
# SIGN = '+' | '-'
# STATEMENT_LIST_PRIME = STATEMENT STATEMENT_LIST_PRIME | \L
# SIMPLE_EXPRESSION_PRIME = 'addop' TERM SIMPLE_EXPRESSION_PRIME | \L
# TERM_PRIME = 'mulop' FACTOR TERM_PRIME | \L
# EXPRESSION_PRIME = \L | 'relop' SIMPLE_EXPRESSION
```

---

## 8. Section G: Build, Usage & Test Verification

### Build Commands
```powershell
cmake -B build -G "MinGW Makefiles"
cmake --build build
```

### Running the Integrated Compiler
```powershell
# Using the LL(1) grammar
.\build\compiler.exe tests\lexical_rules.txt tests\java_grammar.txt tests\phase2_test_if_else.java

# Using the raw Page 3 grammar with Bonus automatic transformation
.\build\compiler.exe tests\lexical_rules.txt tests\java_grammar_raw.txt tests\phase2_test_if_else.java out --transform
```

### Automated Test Suites (9 / 9 Passing)
| Test Executable | Scope | Status |
|---|---|---|
| `test_step0` – `test_step4` | Phase 1 Lexer Generator (Rules, NFA, DFA, Minimization, Scanner) | PASS |
| `test_grammar_reader` | CFG parsing, escapes, curly quotes, validation errors | PASS |
| `test_first_follow` | `FIRST`/`FOLLOW`, LL(1) table, conflict detection, `SYNCH` entries | PASS |
| `test_parser` | Leftmost derivation, lexer adapter, panic-mode recovery, EOF guard | PASS |
| `test_transform` | Direct LR, indirect LR, multi-level left factoring, raw Java CFG → LL(1) | PASS |

---

## 9. Section H: Console Output — Error Detection & Panic-Mode Error Handling

Below are verbatim console outputs demonstrating how the compiler detects syntax/grammar errors and recovers using panic-mode error recovery.

### 9.1 Panic-Mode Error Recovery on `tests/sample_program.java` (`compiler.exe`)
Command:
```powershell
.\build\compiler.exe tests\lexical_rules.txt tests\java_grammar.txt tests\sample_program.java
```
Console Output:
```text
========================================================
     GENERIC COMPILER - PHASE 1 & PHASE 2 PIPELINE      
========================================================
[Phase 1] Parsing lexical rules from: tests\lexical_rules.txt
   -> Loaded 18 token rules.
   -> NFA states: 733 | DFA states: 185 | Minimal DFA states: 44
   -> Saved minimal DFA table to: minimal_dfa_table.txt & minimal_dfa_table.csv

[Phase 2] Reading CFG from: tests\java_grammar.txt
   -> Start symbol: METHOD_BODY | Nonterminals: 18 | Terminals: 18
[Phase 2] Computing FIRST and FOLLOW sets...
   -> Saved FIRST/FOLLOW sets to: first_follow.txt
[Phase 2] Building LL(1) Predictive Parsing Table...
   -> Saved predictive parsing table to: parsing_table.txt & parsing_table.csv
   -> Grammar is LL(1) (0 conflicts).

[Parse] Reading source program from: tests\sample_program.java
[Parse] Running top-down predictive parser (pulling tokens via getNextToken())...
Syntax Error (line 1, col 9): Missing ';' (inserted), found ','
Syntax Error (line 1, col 9): Unexpected ',' while parsing STATEMENT_LIST_PRIME (skipped)
Syntax Error (line 1, col 17): Missing '=' (inserted), found ','
Syntax Error (line 1, col 17): Unexpected ',' while parsing EXPRESSION (skipped)
Syntax Error (line 1, col 24): Unexpected ',' while parsing TERM_PRIME (skipped)
Syntax Error (line 1, col 26): Unexpected 'mnt' while parsing TERM_PRIME (skipped)
   -> Saved 23 streamed tokens to: output_tokens.txt
   -> Saved leftmost derivation (45 sentential forms) to: derivation.txt

========================================================
                      SYMBOL TABLE                      
========================================================
Identifier          Type           First Line  Occurrences 
--------------------------------------------------------
sum                 id             1           1           
count               id             1           1           
pass                id             1           4           
mnt                 id             1           1           
========================================================

========================================================
Lexical errors : 0
Syntax errors  : 6
STATUS: PARSING COMPLETED WITH ERROR RECOVERY
========================================================
```
* **How it recovered:** When encountering `,` after `int sum`, the parser inserted the missing `;`, skipped the unexpected comma/identifier tokens using empty-cell panic recovery, synchronized on `while (pass != 10) { pass = pass + 1; }`, and completed parsing cleanly to EOF.

### 9.2 Additional Panic-Mode Recovery Console Examples (`test_parser.exe`)
**Example A — Extra operator inside an expression (`x = 5 + * 2; x = 1;`):**
```text
Syntax errors: 1
  Syntax Error (line 2, col 9): Unexpected '*' while parsing TERM (skipped)
 [PASS] '*' reported, parser resumed and parsed 'x = 1;'.
```

**Example B — Unclosed block / Unexpected EOF (`while (x < 10) { x = x + 1;`):**
```text
Syntax errors: 1
  Syntax Error (line 4, col 1): Missing '}' (inserted), found end of file
 [PASS] terminated cleanly at EOF (no infinite loop).
```

### 9.3 Non-LL(1) Grammar Rejection (`java_grammar_raw.txt` without `--transform`)
Command:
```powershell
.\build\compiler.exe tests\lexical_rules.txt tests\java_grammar_raw.txt tests\phase2_test_if_else.java
```
Console Output:
```text
[Phase 2] Reading CFG from: tests\java_grammar_raw.txt
   -> Start symbol: METHOD_BODY | Nonterminals: 13 | Terminals: 18
[Phase 2] Computing FIRST and FOLLOW sets...
[Phase 2] Building LL(1) Predictive Parsing Table...

Error: Input grammar is NOT LL(1)! Found 18 conflict(s):
  - Conflict at M[STATEMENT_LIST, float]: STATEMENT_LIST -> STATEMENT  vs  STATEMENT_LIST -> STATEMENT_LIST STATEMENT
  - Conflict at M[STATEMENT_LIST, id]: STATEMENT_LIST -> STATEMENT  vs  STATEMENT_LIST -> STATEMENT_LIST STATEMENT
  ...
  - Conflict at M[EXPRESSION, id]: EXPRESSION -> SIMPLE_EXPRESSION  vs  EXPRESSION -> SIMPLE_EXPRESSION 'relop' SIMPLE_EXPRESSION
  - Conflict at M[SIMPLE_EXPRESSION, id]: SIMPLE_EXPRESSION -> TERM  vs  SIMPLE_EXPRESSION -> SIMPLE_EXPRESSION 'addop' TERM
  - Conflict at M[TERM, id]: TERM -> FACTOR  vs  TERM -> TERM 'mulop' FACTOR
Aborting parsing. See parsing_table.txt for details.
```
* Passing `--transform` automatically eliminates these 18 conflicts via `GrammarTransform` and produces a 0-conflict LL(1) table.
