#pragma once

#include "Grammar.h"
#include "LexicalAnalyzer.h"
#include "Token.h"
#include <functional>
#include <iostream>
#include <string>
#include <vector>

using namespace std;

// Result of one predictive parse run
struct ParseResult {
    bool success = false;            // true only if the input was parsed with 0 syntax errors
    int errorCount = 0;              // number of syntax errors reported (after panic-mode recovery)
    vector<string> errors;           // human-readable syntax error messages, in order
    vector<string> derivation;       // leftmost derivation sentential forms, one per entry
    bool aborted = false;            // true if parsing was stopped (not LL(1) table / step limit)
};

// Tunable behaviour of the parser driver
struct ParserOptions {
    // false: matched terminals appear as grammar terminal names  (int id ; ...)
    // true : matched terminals appear as the actual lexemes      (int x ; ...)
    bool showLexemes = false;

    // Where syntax error messages are printed as they happen (nullptr = silent)
    ostream* errorStream = &cerr;

    // Safety net against runaway loops on a non-LL(1)/left-recursive table
    size_t maxSteps = 1000000;
};

// Stack-based predictive (table-driven, top-down) parser with panic-mode error recovery.
// Consumes the ParsingTable built by Member 2 and pulls tokens from the Phase 1 lexer.
class Parser {
public:
    // A token source: every call returns the next Token; must keep returning EOF at the end
    using TokenSource = function<Token()>;

    Parser(const Grammar& grammar, const ParsingTable& table,
           const ParserOptions& options = ParserOptions());

    // Parse tokens coming straight from the Phase 1 lexer (getNextToken())
    ParseResult parse(LexicalAnalyzer& lexer);

    // Parse tokens from any source (used by unit tests with hand-made token lists)
    ParseResult parse(const TokenSource& nextToken);

    // Convenience: build a TokenSource that replays a fixed token list and then returns EOF
    static TokenSource makeTokenSource(const vector<Token>& tokens);

    // ---- Lexer adapter (public so it can be unit-tested) ----

    // Terminal name a token is "officially" known by in the grammar
    // ("EOF" -> "$", "assign" -> "=", everything else -> tokenClass)
    static string baseTerminal(const Token& tok);

    // Does the token match the terminal expected on top of the stack?
    // (also lets 'addop' tokens match the literal terminals '+' and '-' used by SIGN)
    static bool matchesTerminal(const string& terminalName, const Token& tok);

    // Column used for the table lookup M[nonTerminal, column] for this token
    // (prefers a production cell, then a synch cell, then the base terminal)
    static string lookupColumn(const ParsingTable& table, const string& nonTerminal, const Token& tok);

    // Writes a derivation (one sentential form per line) to a file
    static bool writeDerivationFile(const ParseResult& result, const string& path);

private:
    const Grammar& grammar;
    const ParsingTable& table;
    ParserOptions options;

    string describeLookahead(const Token& tok) const;
    string where(const Token& tok) const;
};