#include "../include/Parser.h"
#include "../include/GrammarReader.h"
#include "../include/RuleParser.h"
#include "../include/NFABuilder.h"
#include "../include/DFABuilder.h"
#include "../include/DFAMinimizer.h"
#include "FirstFollow.h"
#include "TableBuilder.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cassert>
#include <algorithm>

using namespace std;

static string resolveTestPath(const string& relPath) {
    vector<string> candidates = { "tests/" + relPath, "../tests/" + relPath, relPath, "../../tests/" + relPath };
    for (const auto& p : candidates) { ifstream f(p); if (f.good()) return p; }
    return "tests/" + relPath;
}

static bool anyErrorContains(const ParseResult& r, const string& needle) {
    for (const auto& e : r.errors) if (e.find(needle) != string::npos) return true;
    return false;
}

static void printResult(const string& title, const string& program, const ParseResult& r) {
    cout << "\n--- " << title << " ---\nProgram:\n" << program << "\n";
    cout << "Leftmost derivation (" << r.derivation.size() << " lines):\n";
    for (const auto& l : r.derivation) cout << "  " << l << "\n";
    cout << "Syntax errors: " << r.errorCount << "\n";
    for (const auto& e : r.errors) cout << "  " << e << "\n";
}

// ---------------------------------------------------------------------------
// Shared fixtures: Phase 1 lexer + LL(1) Java grammar + parsing table
// ---------------------------------------------------------------------------
struct Fixture {
    DFA dfa;
    Grammar grammar;
    ParsingTable table;

    Fixture() {
        RuleParser rp;
        auto rules = rp.parseFile(resolveTestPath("lexical_rules.txt"));
        assert(!rules.empty());
        dfa = DFAMinimizer::minimize(DFABuilder::buildFromNFA(NFABuilder::buildCombinedNFA(rules)));

        GrammarReader reader;
        bool ok = reader.parseFile(resolveTestPath("java_grammar.txt"), grammar);
        assert(ok);
        FirstFollow ff(grammar);
        table = TableBuilder::build(grammar, ff);
        assert(table.isLL1);
    }

    ParseResult run(const string& program, ostream* errOut = nullptr, bool lexemes = false) {
        ostringstream lexErr;                       // keep lexer noise out of the test output
        LexicalAnalyzer lexer(dfa, program, &lexErr);
        ParserOptions opt;
        opt.errorStream = errOut;
        opt.showLexemes = lexemes;
        Parser parser(grammar, table, opt);
        return parser.parse(lexer);
    }
};

// ---------------------------------------------------------------------------
// TEST 1: tiny hard-coded table (no dependency on other members)
//   S -> A 'b'      A -> 'a' A | \L
// ---------------------------------------------------------------------------
static void testTinyHandBuiltTable() {
    cout << "\n=== TEST 1: TINY HAND-BUILT TABLE ===" << endl;
    Grammar g;
    g.addProduction("S", { Symbol::nonTerminal("A"), Symbol::terminal("b") });
    g.addProduction("A", { Symbol::terminal("a"), Symbol::nonTerminal("A") });
    g.addProduction("A", { Symbol::lambda() });

    ParsingTable t;
    t.nonTerminals = { "S", "A" };
    t.terminals = { "a", "b", "$" };
    t.cells["S"]["a"] = TableEntry::productionEntry(g.productions["S"][0]);
    t.cells["S"]["b"] = TableEntry::productionEntry(g.productions["S"][0]);
    t.cells["A"]["a"] = TableEntry::productionEntry(g.productions["A"][0]);
    t.cells["A"]["b"] = TableEntry::productionEntry(g.productions["A"][1]);
    t.cells["S"]["$"] = TableEntry::synchEntry();
    t.cells["A"]["$"] = TableEntry::synchEntry();

    ParserOptions opt; opt.errorStream = nullptr;
    Parser p(g, t, opt);

    auto tok = [](const string& c) { return Token(c, c, 1, 1); };

    ParseResult ok = p.parse(Parser::makeTokenSource({ tok("a"), tok("a"), tok("b") }));
    assert(ok.success && ok.errorCount == 0);
    vector<string> expected = { "S", "A b", "a A b", "a a A b", "a a b" };
    assert(ok.derivation == expected);

    ParseResult missing = p.parse(Parser::makeTokenSource({ tok("a"), tok("a") }));   // missing 'b'
    assert(!missing.success && anyErrorContains(missing, "Missing 'b'"));

    ParseResult junk = p.parse(Parser::makeTokenSource({ tok("c"), tok("b") }));       // junk 'c'
    assert(!junk.success && anyErrorContains(junk, "(skipped)"));

    ParseResult empty = p.parse(Parser::makeTokenSource({}));                          // empty input
    assert(!empty.success);                                                            // terminates, no hang

    cout << " [PASS] valid input, missing terminal, skipped junk, empty input." << endl;
}

// ---------------------------------------------------------------------------
// TEST 2: lexer adapter rules (Catch 4)
// ---------------------------------------------------------------------------
static void testLexerAdapter(const Fixture& fx) {
    cout << "\n=== TEST 2: LEXER ADAPTER ===" << endl;
    assert(Parser::baseTerminal(Token("EOF", "", 1, 1)) == "$");
    assert(Parser::baseTerminal(Token("assign", "=", 1, 1)) == "=");
    assert(Parser::baseTerminal(Token("relop", ">", 1, 1)) == "relop");

    Token plus("addop", "+", 1, 1), minus("addop", "-", 1, 1);
    assert(Parser::matchesTerminal("addop", plus));
    assert(Parser::matchesTerminal("+", plus));
    assert(Parser::matchesTerminal("-", minus));
    assert(!Parser::matchesTerminal("+", minus));
    assert(Parser::matchesTerminal("=", Token("assign", "=", 1, 1)));

    // Inside SIMPLE_EXPRESSION a '+' must be looked up as the sign '+', not as 'addop'
    assert(Parser::lookupColumn(fx.table, "SIMPLE_EXPRESSION", plus) == "+");
    // After a TERM it is a binary operator
    assert(Parser::lookupColumn(fx.table, "SIMPLE_EXPRESSION_PRIME", plus) == "addop");
    assert(Parser::lookupColumn(fx.table, "STATEMENT", Token("EOF", "", 1, 1)) == "$");
    cout << " [PASS] EOF->$, assign->=, addop <-> '+'/'-' handled." << endl;
}

// ---------------------------------------------------------------------------
// TEST 3: clean program -> 0 errors + full leftmost derivation
// ---------------------------------------------------------------------------
static void testCleanProgram(Fixture& fx) {
    cout << "\n=== TEST 3: CLEAN PAGE-3 PROGRAM (with else) ===" << endl;
    string prog = "int x;\nx = 5;\nif (x > 2)\n{\n  x = 0;\n}\nelse\n{\n  x = 1;\n}\n";
    ParseResult r = fx.run(prog);
    printResult("Clean program", prog, r);

    assert(r.success && r.errorCount == 0);
    // The first lines must follow the PDF's output example (modulo the LL(1) helper nonterminals)
    assert(r.derivation[0] == "METHOD_BODY");
    assert(r.derivation[1] == "STATEMENT_LIST");
    assert(r.derivation[2] == "STATEMENT STATEMENT_LIST_PRIME");
    assert(r.derivation[3] == "DECLARATION STATEMENT_LIST_PRIME");
    assert(r.derivation[4] == "PRIMITIVE_TYPE id ; STATEMENT_LIST_PRIME");
    assert(r.derivation[5] == "int id ; STATEMENT_LIST_PRIME");
    // The last line is the fully derived sentence (terminals only)
    assert(r.derivation.back() ==
           "int id ; id = num ; if ( id relop num ) { id = num ; } else { id = num ; }");
    // Every line contains no nonterminal at the end, and no line is repeated twice in a row
    for (size_t i = 1; i < r.derivation.size(); ++i) assert(r.derivation[i] != r.derivation[i - 1]);

    ParseResult lex = fx.run(prog, nullptr, true);   // lexeme mode
    assert(lex.derivation.back() == "int x ; x = 5 ; if ( x > 2 ) { x = 0 ; } else { x = 1 ; }");

    assert(Parser::writeDerivationFile(r, "derivation_clean.txt"));
    assert(Parser::writeDerivationFile(lex, "derivation_lexemes.txt"));
    cout << " [PASS] 0 errors, " << r.derivation.size() << " derivation lines, written to derivation_clean.txt" << endl;
}

// ---------------------------------------------------------------------------
// TEST 4: PDF snippet (no else) -> 0 errors thanks to optional ELSE_PART
// ---------------------------------------------------------------------------
static void testPdfSnippetWithoutElse(Fixture& fx) {
    cout << "\n=== TEST 4: PDF SNIPPET WITHOUT else ===" << endl;
    string prog = "int x;\nx = 5;\nif (x > 2)\n{\n  x = 0;\n}\n";
    ParseResult r = fx.run(prog);
    printResult("PDF snippet", prog, r);
    assert(r.success && r.errorCount == 0);
    assert(r.derivation.back() == "int id ; id = num ; if ( id relop num ) { id = num ; }");
    assert(Parser::writeDerivationFile(r, "derivation_pdfSnippet.txt"));
    ParseResult lex = fx.run(prog, nullptr, true);   // lexeme mode
    assert(Parser::writeDerivationFile(lex, "derivation_pdfSnippet_lexemes.txt"));
    cout << " [PASS] PDF snippet without else parsed with 0 errors (via ELSE_PART -> \\L)." << endl;
}

static void testPhase1Sample(Fixture& fx) {
    cout << "\n=== TEST 5: PHASE 1 SAMPLE PROGRAM (comma list, while) ===" << endl;
    ifstream f(resolveTestPath("sample_program.java"));
    stringstream ss; ss << f.rdbuf();
    string prog = ss.str();
    ParseResult r = fx.run(prog);
    printResult("Phase 1 sample", prog, r);
    assert(!r.success && r.errorCount > 0);        // grammar allows only 1 id per declaration
    assert(anyErrorContains(r, "Missing ';'"));
    cout << " [PASS] comma-separated declaration reported, parser resumed and finished." << endl;
}

// ---------------------------------------------------------------------------
// TEST 6-8: three programs with syntax errors
// ---------------------------------------------------------------------------
static void testMissingSemicolon(Fixture& fx) {
    cout << "\n=== TEST 6: MISSING ';' ===" << endl;
    string prog = "int x\nx = 5;\n";
    ParseResult r = fx.run(prog);
    printResult("Missing semicolon", prog, r);
    assert(!r.success);
    assert(r.errorCount == 1);
    assert(anyErrorContains(r, "Missing ';' (inserted), found 'x'"));
    // Recovery worked: ';' was inserted in the derivation and the next statement 'x = 5;' was parsed
    assert(r.derivation.back() == "int id ; id = num ;");
    cout << " [PASS] exactly 1 error, parsing resumed at 'x = 5;'." << endl;
}

static void testExtraTokenInExpression(Fixture& fx) {
    cout << "\n=== TEST 7: EXTRA TOKEN IN EXPRESSION (x = 5 + * 2;) ===" << endl;
    string prog = "int x;\nx = 5 + * 2;\nx = 1;\n";
    ParseResult r = fx.run(prog);
    printResult("Extra token", prog, r);
    assert(!r.success);
    assert(anyErrorContains(r, "Unexpected '*' while parsing TERM"));
    assert(r.derivation.back() == "int id ; id = num addop num ; id = num ;");
    cout << " [PASS] '*' reported, parser resumed and parsed 'x = 1;'." << endl;
}

static void testUnexpectedEof(Fixture& fx) {
    cout << "\n=== TEST 8: UNEXPECTED EOF (unclosed block) ===" << endl;
    string prog = "while (x < 10)\n{\n  x = x + 1;\n";
    ParseResult r = fx.run(prog);
    printResult("Unexpected EOF", prog, r);
    assert(!r.success);
    assert(anyErrorContains(r, "Missing '}'"));
    assert(anyErrorContains(r, "found end of file"));
    assert(r.derivation.back() == "while ( id relop num ) { id = id addop num ; }");
    cout << " [PASS] terminated cleanly at EOF (no infinite loop)." << endl;
}

static void testGarbageAndTrailingInput(Fixture& fx) {
    cout << "\n=== TEST 9: STRAY '}' AND EMPTY PROGRAM ===" << endl;
    ParseResult a = fx.run("int x; } int y;");
    assert(!a.success && anyErrorContains(a, "Unexpected '}'"));
    ParseResult b = fx.run("");
    assert(!b.success);                       // METHOD_BODY needs at least one statement
    ParseResult c = fx.run(") ) ) ;");
    assert(!c.success);
    cout << " [PASS] stray tokens skipped, empty/garbage input terminates." << endl;
}

static void testNonLL1Refused() {
    cout << "\n=== TEST 10: NON-LL(1) TABLE IS REFUSED ===" << endl;
    Grammar g;
    g.addProduction("S", { Symbol::terminal("a") });
    ParsingTable t;
    t.isLL1 = false;
    t.conflicts.push_back("Conflict at [S, a]");
    ParserOptions opt; opt.errorStream = nullptr;
    ParseResult r = Parser(g, t, opt).parse(Parser::makeTokenSource({}));
    assert(r.aborted && !r.success);
    cout << " [PASS] parser refuses to run on a non-LL(1) table." << endl;
}

int main() {
    cout << "====== PHASE 2 / MEMBER 3: PARSER DRIVER TESTS ======" << endl;
    testTinyHandBuiltTable();
    Fixture fx;
    testLexerAdapter(fx);
    testCleanProgram(fx);
    testPdfSnippetWithoutElse(fx);
    testPhase1Sample(fx);
    testMissingSemicolon(fx);
    testExtraTokenInExpression(fx);
    testUnexpectedEof(fx);
    testGarbageAndTrailingInput(fx);
    testNonLL1Refused();
    cout << "\n====== ALL PARSER TESTS PASSED ======" << endl;
    return 0;
}