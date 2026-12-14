#pragma once

#include "Grammar.h"
#include <string>
#include <vector>
#include <map>
#include <set>
#include <iostream>

using namespace std;

// Computes FIRST and FOLLOW sets of a grammar.
// Sets hold terminal names, plus "\L" (lambda) in FIRST and "$" (end marker) in FOLLOW.
class FirstFollow {
public:
    static const string LAMBDA; // "\L"
    static const string END;    // "$"

    // Computes both sets now; keeps a reference to g, so g must outlive this object
    explicit FirstFollow(const Grammar& g);

    // FIRST of one symbol (terminal -> {itself}, nonterminal -> its FIRST set)
    set<string> firstOf(const Symbol& s) const;

    // FIRST(Y1 Y2 ... Yk); contains "\L" only if every Yi is nullable
    set<string> firstOfSequence(const vector<Symbol>& seq) const;

    const set<string>& first(const string& nonTerminal) const;
    const set<string>& follow(const string& nonTerminal) const;

    // Prints FIRST and FOLLOW of every nonterminal, in grammar order
    void print(ostream& out) const;

private:
    const Grammar& grammar;
    map<string, set<string>> firstSets;
    map<string, set<string>> followSets;

    void computeFirst();
    void computeFollow();
};
