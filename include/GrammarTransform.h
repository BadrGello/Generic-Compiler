#pragma once

#include "Grammar.h"
#include <iostream>
#include <string>

using namespace std;

// Bonus Task: Automatic CFG transformations to prepare a grammar for LL(1) parsing.
// Order of operations:
//   1. eliminateLeftRecursion()  (Algorithm 4.19: indirect + direct left recursion)
//   2. leftFactor()              (Algorithm 4.21: iterative longest-common-prefix factoring)
class GrammarTransform {
public:
    // Eliminates indirect and direct left recursion in-place (Algorithm 4.19).
    // Returns true if the grammar was modified.
    static bool eliminateLeftRecursion(Grammar& grammar);

    // Performs iterative left factoring in-place (Algorithm 4.21).
    // Returns true if the grammar was modified.
    static bool leftFactor(Grammar& grammar);

    // Runs eliminateLeftRecursion followed by leftFactor.
    // Returns true if either step modified the grammar.
    static bool transform(Grammar& grammar);

    // Prints grammar productions in '# LHS = RHS1 | RHS2' format (re-readable by GrammarReader).
    static void writeGrammar(const Grammar& grammar, ostream& out);

    // Saves the grammar to a file in GrammarReader format.
    static bool saveGrammarFile(const Grammar& grammar, const string& path);

private:
    // Concatenates two RHS symbol sequences, stripping redundant \L symbols.
    static vector<Symbol> concatRhs(const vector<Symbol>& a, const vector<Symbol>& b);

    // Checks if a production list already contains an identical RHS.
    static bool containsRhs(const vector<Production>& prods, const vector<Symbol>& rhs);

    // Eliminates direct left recursion for a single nonterminal A.
    static bool eliminateDirectLeftRecursion(Grammar& grammar, const string& nt);

    // Performs one left-factoring pass on a single nonterminal A.
    static bool leftFactorOnce(Grammar& grammar, const string& nt);
};
