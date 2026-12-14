#include "../include/GrammarReader.h"
#include <iostream>
#include <fstream>
#include <cassert>
#include <algorithm>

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

void printGrammarSummary(const string& title, const Grammar& g) {
    cout << "\n--- " << title << " ---" << endl;
    cout << "Start Symbol: " << g.startSymbol << endl;
    cout << "Nonterminals (" << g.nonTerminalsOrder.size() << "): ";
    for (size_t i = 0; i < g.nonTerminalsOrder.size(); ++i) {
        if (i > 0) cout << ", ";
        cout << g.nonTerminalsOrder[i];
    }
    cout << endl;

    cout << "Terminals (" << g.terminals.size() << "): ";
    bool first = true;
    for (const auto& t : g.terminals) {
        if (!first) cout << ", ";
        cout << "'" << t << "'";
        first = false;
    }
    cout << "\nProductions:" << endl;
    for (const auto& nt : g.nonTerminalsOrder) {
        for (const auto& prod : g.productions.at(nt)) {
            cout << "  " << prod.toString() << endl;
        }
    }
}

void testRawPdfGrammar() {
    cout << "\n=== TEST 1: RAW PAGE 3 JAVA GRAMMAR ===" << endl;
    GrammarReader reader;
    Grammar g;
    string path = resolveTestPath("java_grammar_raw.txt");

    bool ok = reader.parseFile(path, g);
    assert(ok && "Raw Java grammar should parse cleanly");
    assert(!reader.hasErrors());
    assert(g.startSymbol == "METHOD_BODY");
    assert(g.nonTerminalsOrder.size() == 13);

    // Check multi-line STATEMENT has 4 productions
    assert(g.productions["STATEMENT"].size() == 4);

    // Check ASSIGNMENT contains '=' terminal cleanly
    const auto& assignProds = g.productions["ASSIGNMENT"];
    assert(assignProds.size() == 1);
    assert(assignProds[0].rhs.size() == 4);
    assert(assignProds[0].rhs[0] == Symbol::terminal("id"));
    assert(assignProds[0].rhs[1] == Symbol::terminal("="));
    assert(assignProds[0].rhs[2] == Symbol::nonTerminal("EXPRESSION"));
    assert(assignProds[0].rhs[3] == Symbol::terminal(";"));

    printGrammarSummary("Raw Java CFG Summary", g);
    cout << " [PASS] Raw Page 3 CFG parsed and validated successfully." << endl;
}

void testConvertedLL1Grammar() {
    cout << "\n=== TEST 2: HAND-CONVERTED LL(1) JAVA GRAMMAR ===" << endl;
    GrammarReader reader;
    Grammar g;
    string path = resolveTestPath("java_grammar.txt");

    bool ok = reader.parseFile(path, g);
    assert(ok && "LL(1) Java grammar should parse cleanly");
    assert(g.startSymbol == "METHOD_BODY");
    assert(g.nonTerminalsOrder.size() == 18);

    // Verify helper _PRIME rules and optional ELSE_PART contain lambda productions
    vector<string> nullableRules = {
        "STATEMENT_LIST_PRIME",
        "ELSE_PART",
        "EXPRESSION_PRIME",
        "SIMPLE_EXPRESSION_PRIME",
        "TERM_PRIME"
    };
    for (const auto& rName : nullableRules) {
        assert(g.nonTerminals.count(rName) == 1);
        const auto& prods = g.productions[rName];
        assert(prods.size() == 2);
        assert(prods[1].isLambda());
    }

    // Verify IF delegates optional else clause to ELSE_PART
    assert(g.productions["IF"].size() == 1);
    assert(g.productions["IF"][0].rhs.back() == Symbol::nonTerminal("ELSE_PART"));

    printGrammarSummary("LL(1) Java CFG Summary", g);
    cout << " [PASS] Hand-converted LL(1) CFG parsed cleanly with all _PRIME, ELSE_PART, and \\L rules." << endl;
}

void testEscapesAndCurlyQuotes() {
    cout << "\n=== TEST 3: ESCAPES & PDF CURLY QUOTES ===" << endl;
    // Includes UTF-8 curly quotes ‘ ’ and escaped \| and \'
    string input =
        "# EXPR = \xE2\x80\x98" "id\xE2\x80\x99 '=' \\| | '\\'' | \\L\n";

    GrammarReader reader;
    Grammar g;
    bool ok = reader.parseContent(input, g);
    assert(ok);
    assert(g.startSymbol == "EXPR");
    assert(g.productions["EXPR"].size() == 3);
    assert(g.productions["EXPR"][0].rhs[0] == Symbol::terminal("id"));
    assert(g.productions["EXPR"][0].rhs[1] == Symbol::terminal("="));
    assert(g.productions["EXPR"][0].rhs[2] == Symbol::terminal("|"));
    assert(g.productions["EXPR"][1].rhs[0] == Symbol::terminal("'"));
    assert(g.productions["EXPR"][2].isLambda());

    cout << " [PASS] Escapes (\\|, \\'), curly quotes, and \\L handled properly." << endl;
}

void testBrokenGrammars() {
    cout << "\n=== TEST 4: BROKEN GRAMMAR VALIDATION ===" << endl;

    struct BrokenCase {
        string label;
        string content;
        string expectedErrSubstr;
    };

    vector<BrokenCase> cases = {
        {"Undefined nonterminal",   "# A = B\n",              "Undefined nonterminal 'B'"},
        {"Unclosed single quote",   "# A = 'id\n",            "Unclosed single quote"},
        {"Empty RHS",               "# A =   \n",             "Empty RHS"},
        {"Trailing pipe empty alt", "# A = 'x' |\n",          "Empty production alternative"},
        {"Empty quotes",            "# A = ''\n",             "Empty quoted terminal"},
        {"Missing '=' with quote",  "# A 'id' '='\n",        "Missing '=' separator"},
        {"Missing '#' at start",    "A = 'id'\n",             "Rule must start with '#'"},
        {"Apostrophe in NT name",   "# A' = 'x'\n",           "quotes are reserved for terminals"}
    };

    // Pass nullptr to suppress expected error noise on stderr during negative tests
    GrammarReader silentReader(nullptr);

    for (const auto& tc : cases) {
        Grammar g;
        bool ok = silentReader.parseContent(tc.content, g);
        assert(!ok && "Broken grammar must return false");
        assert(silentReader.hasErrors());

        bool foundMsg = false;
        for (const auto& err : silentReader.getErrors()) {
            if (err.find(tc.expectedErrSubstr) != string::npos) {
                foundMsg = true;
                break;
            }
        }
        assert(foundMsg && "Expected specific error diagnostic message");
        cout << " [PASS] Caught [" << tc.label << "] -> " << silentReader.getErrors()[0] << endl;
    }

    // Missing file test
    Grammar g;
    assert(!silentReader.parseFile("nonexistent_grammar_file.txt", g));
    cout << " [PASS] Caught missing file cleanly." << endl;
}

int main() {
    cout << "====================================================" << endl;
    cout << "        PHASE 2 - PART 1: GRAMMAR READER TESTS      " << endl;
    cout << "====================================================" << endl;

    testRawPdfGrammar();
    testConvertedLL1Grammar();
    testEscapesAndCurlyQuotes();
    testBrokenGrammars();

    cout << "\nALL GRAMMAR READER TESTS PASSED SUCCESSFULLY!" << endl;
    cout << "====================================================" << endl;
    return 0;
}
