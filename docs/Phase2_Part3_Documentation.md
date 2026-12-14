# Phase 2 — Part 3: Predictive Parser Driver & Panic-Mode Recovery (Member 3)

Files: `include/Parser.h`, `src/Parser.cpp`, `tests/test_parser.cpp`
(`tests/TestTableHelper.h` is a temporary stand-in for Member 2's `TableBuilder`.)

## B. Parsing and Panic-Mode Error Recovery

### Data structures
* **Parse stack** – `vector<Symbol>`; the back is the top. The bottom is always `$` (`Symbol::endMarker()`), above it the start symbol.
* **Matched prefix** – `vector<string>` of terminals already consumed. Sentential form at any moment = *matched prefix* + *stack from top to bottom (without `$`)*. This is how every leftmost-derivation line is produced.
* **ParseResult** – `success`, `errorCount`, `errors[]`, `derivation[]`, `aborted`.
* **TokenSource** – `function<Token()>`; the driver calls it for every lookahead, so the real Phase 1 `LexicalAnalyzer::getNextToken()` and test token lists use the same code path.

### Algorithm (table-driven, Dragon-book Algorithm 4.31)
```
push $, push StartSymbol; a = next token
loop:
  X = top of stack
  X == $            : a == EOF -> accept;  else error "unexpected token after end" and skip a
  X is terminal     : matches a -> pop, append to matched prefix, a = next token
                      else error "Missing X (inserted)": pop X, keep a
  X is nonterminal  : M[X, a] = production -> pop X, push RHS reversed (nothing for \L), print sentential form
                      M[X, a] = synch      -> error, pop X, keep a
                      M[X, a] = empty      -> error, skip a   (if a == EOF: pop X instead, so it always terminates)
```

### Lexer adapter (agreed convention, Catch 4 in `Phase2_README.md`)
| Phase 1 token | Terminal used by the parser |
|---|---|
| `EOF` | `$` |
| `assign` | `=` |
| `addop` (`+`/`-`) | `addop` for binary operators, **or** the literal `+` / `-` when the current row expects the sign (`SIGN`) |

`Parser::lookupColumn` tries the base terminal and the lexeme and prefers a production cell, then a synch cell. `Parser::matchesTerminal` lets an `addop` token match both `'addop'` and `'+'`/`'-'`. No change to `lexical_rules.txt` is needed.

### Panic-mode recovery
| Situation | Message | Action |
|---|---|---|
| Terminal on top ≠ lookahead | `Missing 't' (inserted), found 'x'` | pop `t`, do not read input |
| `M[A,a]` empty | `Unexpected 'a' while parsing A (skipped)` | skip token `a` |
| `M[A,a]` empty and `a` = EOF | `Unexpected end of file while parsing A (popping A)` | pop `A` (guarantees termination) |
| `M[A,a]` = synch | `Unexpected 'a' while parsing A (popping A)` | pop `A`, keep `a` |
| `$` on top, input left | `Unexpected 'a' after the end of the program (skipped)` | skip token |

Every message starts with `Syntax Error (line L, col C):`. Each step pops a symbol, consumes a token, or expands a production, and a `maxSteps` guard stops runaway loops on bad tables. If `table.isLL1 == false` the parser refuses to run and reports it.

## D. Leftmost-derivation output
One sentential form per line, starting with the start symbol, one line per expansion. Terminals are printed by grammar name (`id`, `num`, `relop`, …); set `ParserOptions::showLexemes = true` to print the real lexemes (`x`, `5`, `>`). Written with `Parser::writeDerivationFile(result, "derivation.txt")`.

Clean program `int x; x = 5; if (x > 2) { x = 0; } else { x = 1; }` (50 lines, 0 errors), beginning:
```
METHOD_BODY
STATEMENT_LIST
STATEMENT STATEMENT_LIST_PRIME
DECLARATION STATEMENT_LIST_PRIME
PRIMITIVE_TYPE id ; STATEMENT_LIST_PRIME
int id ; STATEMENT_LIST_PRIME
...
int id ; id = num ; if ( id relop num ) { id = num ; } else { id = num ; }
```

### Error-recovery results (`tests/test_parser.cpp`)
| Program | Errors reported | Recovery |
|---|---|---|
| `int x` ⏎ `x = 5;` | `Missing ';' (inserted), found 'x'` | 1 error, rest parsed |
| `x = 5 + * 2;` | `Unexpected '*' while parsing TERM (skipped)` | 1 error, next statement parsed |
| `while (x < 10) { x = x + 1;` | `Missing '}' (inserted), found end of file` | terminates at EOF |
| PDF snippet (no `else`) | `Missing 'else'`, `Missing '{'`, `Unexpected end of file while parsing STATEMENT`, `Missing '}'` | terminates at EOF |
| Phase 1 sample (`int sum , count ...`) | `Missing ';'` then skipped `,` tokens | resumes, finishes |

## Assumptions
* The PDF snippet without `else` is *not* valid for the PDF's own grammar (`IF` requires `else`), so it is used as an error-recovery test; the clean test adds the `else` branch.
* The Phase 1 sample uses `int a, b;`, which the single-`id` declaration rule does not allow, so it is also an error-recovery demonstration.
* A non-LL(1) table is rejected instead of guessing one of the conflicting productions.