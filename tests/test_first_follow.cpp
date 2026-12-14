#include "../include/GrammarReader.h"
#include "../include/FirstFollow.h"
#include "../include/TableBuilder.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cassert>

using namespace std;

string resolveTestPath(const string& relPath) {
    vector<string> candidates = {
        "tests/" + relPath,
        "../tests/" + relPath,
        relPath,
        "../../tests/" + relPath
    };
    for (const auto& p : candidates) {
        ifstream f(p);
        if (f.good()) return p;
    }
    return "tests/" + relPath;
}

Grammar readGrammar(const string& text) {
    GrammarReader reader;
    Grammar g;
    bool ok = reader.parseContent(text, g);
    assert(ok && "test grammar should parse");
    return g;
}

// Textbook expression grammar (Dragon Book 4.28), E' written as E_PRIME
const string EXPR_GRAMMAR =
    "# E = T E_PRIME\n"
    "# E_PRIME = '+' T E_PRIME | \\L\n"
    "# T = F T_PRIME\n"
    "# T_PRIME = '*' F T_PRIME | \\L\n"
    "# F = '(' E ')' | 'id'\n";

void testExpressionFirstFollow() {
    cout << "\n=== TEST 1: TEXTBOOK FIRST/FOLLOW ===" << endl;
    Grammar g = readGrammar(EXPR_GRAMMAR);
    FirstFollow sets(g);
    sets.print(cout);

    assert((sets.first("E") == set<string>{"(", "id"}));
    assert((sets.first("T") == set<string>{"(", "id"}));
    assert((sets.first("F") == set<string>{"(", "id"}));
    assert((sets.first("E_PRIME") == set<string>{"+", "\\L"}));
    assert((sets.first("T_PRIME") == set<string>{"*", "\\L"}));

    assert((sets.follow("E") == set<string>{")", "$"}));
    assert((sets.follow("E_PRIME") == set<string>{")", "$"}));
    assert((sets.follow("T") == set<string>{"+", ")", "$"}));
    assert((sets.follow("T_PRIME") == set<string>{"+", ")", "$"}));
    assert((sets.follow("F") == set<string>{"+", "*", ")", "$"}));

    // Sequence edge cases: empty sequence and all-nullable sequence give lambda
    assert((sets.firstOfSequence({}) == set<string>{"\\L"}));
    vector<Symbol> nullablePair = {Symbol::nonTerminal("E_PRIME"), Symbol::nonTerminal("T_PRIME")};
    assert((sets.firstOfSequence(nullablePair) == set<string>{"+", "*", "\\L"}));
    cout << "PASS" << endl;
}

void testExpressionTable() {
    cout << "\n=== TEST 2: TEXTBOOK PARSING TABLE ===" << endl;
    Grammar g = readGrammar(EXPR_GRAMMAR);
    FirstFollow sets(g);
    ParsingTable table = TableBuilder::build(g, sets);
    TableBuilder::writeText(table, cout);

    assert(table.isLL1 && table.conflicts.empty());
    assert(table.get("E", "id").production.toString() == "E -> T E_PRIME");
    assert(table.get("E_PRIME", "+").production.toString() == "E_PRIME -> '+' T E_PRIME");
    assert(table.get("E_PRIME", ")").production.isLambda());
    assert(table.get("T_PRIME", "+").production.isLambda());
    assert(table.get("F", "(").production.toString() == "F -> '(' E ')'");

    // SYNCH from FOLLOW only in cells that had no production
    assert(table.get("E", ")").isSynch());
    assert(table.get("F", "+").isSynch());
    assert(table.get("E", "+").isEmpty());   // '+' is not in FOLLOW(E)
    assert(table.get("E_PRIME", "$").isProduction()); // lambda rule kept, not overwritten

    // "\L" must never be a column, "$" must be the last one
    for (const auto& t : table.terminals) assert(t != "\\L");
    assert(table.terminals.back() == "$");
    cout << "PASS" << endl;
}

void testDanglingElseConflict() {
    cout << "\n=== TEST 3: DANGLING ELSE IS NOT LL(1) ===" << endl;
    Grammar g = readGrammar(
        "# S = 'i' E 't' S S_PRIME | 'a'\n"
        "# S_PRIME = 'e' S | \\L\n"
        "# E = 'b'\n");
    FirstFollow sets(g);
    ParsingTable table = TableBuilder::build(g, sets);
    TableBuilder::writeText(table, cout);

    assert(!table.isLL1);
    assert(table.conflicts.size() == 1);
    assert(table.conflicts[0].find("M[S_PRIME, e]") != string::npos);
    cout << "PASS" << endl;
}

void testJavaGrammars() {
    cout << "\n=== TEST 4: JAVA GRAMMARS (LL(1) VERSION AND RAW PDF VERSION) ===" << endl;
    GrammarReader reader;
    Grammar ll1;
    assert(reader.parseFile(resolveTestPath("java_grammar.txt"), ll1));
    FirstFollow sets(ll1);
    sets.print(cout);
    ParsingTable table = TableBuilder::build(ll1, sets);
    assert(table.isLL1 && "hand-converted Java grammar must have no conflicts");
    assert(table.get("STATEMENT_LIST_PRIME", "$").production.isLambda());
    assert(table.get("STATEMENT", "id").production.toString() == "STATEMENT -> ASSIGNMENT");
    assert(TableBuilder::exportFiles(table, "java_parsing_table"));
    cout << "Wrote java_parsing_table.txt and java_parsing_table.csv" << endl;

    // The raw PDF grammar is left recursive, so it must be rejected
    GrammarReader rawReader;
    Grammar raw;
    assert(rawReader.parseFile(resolveTestPath("java_grammar_raw.txt"), raw));
    FirstFollow rawSets(raw);
    ParsingTable rawTable = TableBuilder::build(raw, rawSets);
    assert(!rawTable.isLL1);
    cout << "Raw grammar conflicts: " << rawTable.conflicts.size() << endl;
    cout << "PASS" << endl;
}

int main() {
    testExpressionFirstFollow();
    testExpressionTable();
    testDanglingElseConflict();
    testJavaGrammars();
    cout << "\nAll FIRST/FOLLOW and table tests passed." << endl;
    return 0;
}
