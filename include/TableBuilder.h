#pragma once

#include "Grammar.h"
#include "FirstFollow.h"
#include <string>
#include <iostream>

using namespace std;

// Builds the LL(1) predictive parsing table and writes it out
class TableBuilder {
public:
    // Fills M[A, a] from FIRST/FOLLOW, records conflicts, then adds SYNCH entries
    static ParsingTable build(const Grammar& grammar, const FirstFollow& sets);

    // Readable list of every non-empty cell, then the conflict report
    static void writeText(const ParsingTable& table, ostream& out);

    // Full grid: one row per nonterminal, one column per terminal (empty cell = "-")
    static void writeCsv(const ParsingTable& table, ostream& out);

    // Writes <basePath>.txt and <basePath>.csv; returns false if a file cannot be opened
    static bool exportFiles(const ParsingTable& table, const string& basePath);
};
