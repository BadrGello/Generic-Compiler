# Phase 2 - Part 1: Grammar Reader, Data Structures & Java LL(1) CFG

## 1. Overview
Part 1 builds the Context-Free Grammar (CFG) front-end for the Phase 2 LL(1) Parser Generator. It reads a grammar specification file (`# LHS = RHS`), validates syntax and symbol definitions, stores the grammar in shared C++ data structures mirroring the formal 4-tuple `G = (T, NT, S, P)`, and provides the hand-converted LL(1) Java subset grammar (`tests/java_grammar.txt`) ready for downstream `FIRST`/`FOLLOW`, table construction, and parsing.

---

## 2. Data Structures Used (Section A)

All shared Phase 2 data structures are defined in [`include/Grammar.h`](../include/Grammar.h) using `using namespace std;`:

### 2.1 `SymbolType` Enum & `Symbol` Struct
Represents an atomic grammar element appearing on a production RHS or the predictive parser stack:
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
* **Why this structure**: Separating `TERMINAL` from `NON_TERMINAL`, `LAMBDA`, and `END_MARKER` guarantees zero ambiguity even when a nonterminal and terminal share similar words (e.g., `IF` vs `'if'`, `WHILE` vs `'while'`). Defining `operator<` also lets `Symbol` live cleanly inside `set<Symbol>` and `map` containers during `FIRST`/`FOLLOW` computation.

### 2.2 `Production` Struct
Encapsulates a single grammar rule alternative `LHS -> RHS[0] RHS[1] ...`:
```cpp
struct Production {
    string lhs;
    vector<Symbol> rhs;
};
```
* An epsilon production stores `{ Symbol::lambda() }` (`isLambda() == true`), allowing uniform iteration during table construction and stack expansion.

### 2.3 `Grammar` Struct
Stores the complete CFG `G = (T, NT, S, P)` shared across all Phase 2 modules:
* `string startSymbol`: Automatically set to the LHS of the first production rule (e.g. `METHOD_BODY`).
* `vector<string> nonTerminalsOrder`: Preserves nonterminal declaration order (required for consistent table row display and ordered left-recursion elimination).
* `set<string> nonTerminals`: Set `NT` of all defined nonterminals.
* `set<string> terminals`: Set `T` of all terminal tokens (excluding `\L` and `$`).
* `map<string, vector<Production>> productions`: Maps each nonterminal `A` to all of its alternative productions.
* `makeFreshNonTerminal(base)`: Generates collision-free helper nonterminals using the `_PRIME` suffix (`TERM_PRIME`, `STATEMENT_LIST_PRIME`) rather than `'`, avoiding quote conflicts in text files.

### 2.4 `TableEntry` & `ParsingTable` Structs
Represents the 2D LL(1) Predictive Parsing Table `M[NonTerminal, Terminal]`:
* `TableEntry::Kind`: `{ EMPTY, PRODUCTION, SYNCH }` to support normal expansion, empty error cells, and `synch` panic-mode recovery entries.
* `ParsingTable`: Stores row/column headers (`nonTerminals`, `terminals` including `$`), lookup cells (`cells[A][a]`), `bool isLL1`, and `vector<string> conflicts` for reporting non-LL(1) collisions.

---

## 3. Algorithms & Techniques in `GrammarReader`

Implemented in [`include/GrammarReader.h`](../include/GrammarReader.h) and [`src/GrammarReader.cpp`](../src/GrammarReader.cpp):

1. **Input Normalization**:
   - Strips UTF-8 BOM headers if present.
   - Normalizes Word curly single quotes (`‘` / `’`) to ASCII `'` so rules copied from PDF documents parse reliably.
2. **Multi-Line Rule Grouping**:
   - Scans line by line with 1-based line numbers.
   - Any trimmed non-empty line starting with `#` opens a new rule; subsequent lines (such as `| IF`, `| WHILE`) append onto the active rule until the next `#` or EOF.
   - Rejects content appearing before the first `#` rule with line-numbered errors.
3. **Quote-Aware LHS / RHS Splitting**:
   - Locates `=` to separate `LHS` from `RHS`.
   - Detects missing `=` even when `'='` appears as a quoted terminal on the RHS (e.g., checking if spaces appear before the matched `=`).
   - Rejects spaces or single quotes inside `LHS` (instructing authors to use `_PRIME` instead of `'`).
4. **Quote- & Escape-Aware Alternation Splitting**:
   - Splits `RHS` on unquoted, unescaped `|` only (`inQuotes` tracking + backslash escape lookahead so `'|'` and `\|` remain literal symbols).
   - Catches unclosed single quotes and empty alternatives (e.g. trailing `|`).
5. **Symbol Tokenization**:
   - `'...'` $\to$ `Symbol::terminal(...)` (resolving `\'`, `\\`, etc., and rejecting empty `''`).
   - `\L` $\to$ `Symbol::lambda()`.
   - Escaped non-lambda character outside quotes (e.g. `\|`) $\to$ `Symbol::terminal(...)`.
   - Unquoted identifier $\to$ `Symbol::nonTerminal(...)`.
6. **Post-Parse Validation (`validateGrammar`)**:
   - Ensures the grammar is non-empty and verifies every nonterminal referenced on any RHS is defined as an LHS somewhere in the file.
7. **Hand-Converted LL(1) Java CFG (`tests/java_grammar.txt`)**:
   - Eliminated immediate left recursion in `STATEMENT_LIST`, `SIMPLE_EXPRESSION`, and `TERM`.
   - Left-factored common `SIMPLE_EXPRESSION` prefix in `EXPRESSION`.
   - Factored optional `else` into `ELSE_PART = 'else' '{' STATEMENT '}' | \L` so both `if (...) { ... }` and `if (...) { ... } else { ... }` parse without errors.
   - Kept the untouched original Page 3 CFG in [`tests/java_grammar_raw.txt`](../tests/java_grammar_raw.txt) for testing the Bonus automatic grammar transformer.

---

## 4. Assumptions & Justifications

1. **Rule Format (`# LHS = RHS`)**: Follows the Page 3 input file example (`# METHOD_BODY = STATEMENT_LIST`) rather than Page 2's `::=`, matching the assignment's concrete example and test cases.
2. **Helper Nonterminal Naming (`_PRIME`)**: Because `'` delimiters enclose terminal tokens, generated/transformed nonterminals use `_PRIME` (`STATEMENT_LIST_PRIME`, `EXPRESSION_PRIME`, `SIMPLE_EXPRESSION_PRIME`, `TERM_PRIME`) instead of `'`.
3. **Start Symbol Convention**: The LHS of the first `#` rule in the file is treated as the grammar's start symbol `S`.
4. **Page 3 Expression Layering**: Used Page 3's precedence-layered grammar (`EXPRESSION` -> `SIMPLE_EXPRESSION` -> `TERM` -> `FACTOR`) rather than Page 2's flat `E -> E op E`, because flat binary expressions remain ambiguous and non-LL(1) even after left-recursion removal.
5. **Optional `else` via `ELSE_PART` (Still 100% LL(1))**: Page 3's `IF` rule requires `'else'`, while Page 3's own test snippet omits `else`. Factoring `ELSE_PART = 'else' '{' STATEMENT '}' | \L` in [`tests/java_grammar.txt`](../tests/java_grammar.txt) keeps the grammar completely LL(1) because every `if` body is wrapped in `'{' STATEMENT '}'` (`FIRST(ELSE_PART) = {'else'}` and `FOLLOW(ELSE_PART) = {'int', 'float', 'if', 'while', 'id', '}', '$'}`, which are strictly disjoint). Both [`tests/phase2_test_if_only.java`](../tests/phase2_test_if_only.java) and [`tests/phase2_test_if_else.java`](../tests/phase2_test_if_else.java) are included for verification, while [`tests/java_grammar_raw.txt`](../tests/java_grammar_raw.txt) preserves the original unmodified PDF rules.

---

## 5. Verification & Test Results

[`tests/test_grammar_reader.cpp`](../tests/test_grammar_reader.cpp) verifies all features across 4 test suites:
* **Test 1 (Raw Page 3 Java CFG)**: Parsed [`tests/java_grammar_raw.txt`](../tests/java_grammar_raw.txt) — 13 nonterminals, 18 terminals, `startSymbol = METHOD_BODY`, multi-line `STATEMENT` (4 productions), and `'='` terminal inside `ASSIGNMENT`.
* **Test 2 (Hand-Converted LL(1) Java CFG)**: Parsed [`tests/java_grammar.txt`](../tests/java_grammar.txt) — 18 nonterminals including all 4 `_PRIME` helper nonterminals and `ELSE_PART` with `\L` productions.
* **Test 3 (Escapes & Curly Quotes)**: Verified `‘id’`, `\|`, `\'`, `'='`, and `\L`.
* **Test 4 (Broken Grammar Diagnostics)**: Verified exact error catching on 9 invalid cases (undefined nonterminal, unclosed quote, empty RHS, trailing `|`, empty `''`, missing `=`, missing `#`, apostrophe in nonterminal name, and missing file).
