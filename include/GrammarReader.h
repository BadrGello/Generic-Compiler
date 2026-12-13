#pragma once

#include "Grammar.h"
#include <string>
#include <vector>
#include <iostream>

using namespace std;

// Reads and validates a CFG specification file (# LHS = RHS) into a Grammar struct
class GrammarReader {
public:
    explicit GrammarReader(ostream* errStream = &cerr);

    // Parses a grammar file from disk; returns true if valid with no errors
    bool parseFile(const string& filePath, Grammar& outGrammar);

    // Parses grammar rules from an in-memory string; returns true if valid with no errors
    bool parseContent(const string& content, Grammar& outGrammar);

    // Validates semantic consistency of a Grammar (e.g. undefined nonterminals, empty rules)
    static bool validateGrammar(const Grammar& grammar, vector<string>& outErrors);

    const vector<string>& getErrors() const { return errors; }
    bool hasErrors() const { return !errors.empty(); }

private:
    vector<string> errors;
    ostream* errorStream = &cerr;

    void reportError(const string& msg);

    static string trim(const string& str);
    static string normalizeInput(const string& content);

    // Groups multi-line '# LHS = RHS' rules along with their starting line number
    bool groupRules(const string& content, vector<pair<int, string>>& outRules);

    // Splits RHS string on unquoted, unescaped '|' characters
    bool splitAlternatives(const string& rhs, int lineNum, const string& lhs, vector<string>& outAlts);

    // Tokenizes a single alternative RHS into Symbols (terminals, nonterminals, \L)
    bool tokenizeAlternative(const string& alt, int lineNum, const string& lhs, vector<Symbol>& outSymbols);
};
