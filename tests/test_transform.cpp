#include "../include/GrammarTransform.h"
#include "../include/GrammarReader.h"
#include "../include/FirstFollow.h"
#include "../include/TableBuilder.h"
#include "../include/Parser.h"
#include "../include/RuleParser.h"
#include "../include/NFABuilder.h"
#include "../include/DFABuilder.h"
#include "../include/DFAMinimizer.h"

#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace std;

static string resolveTestPath(const string& relPath) {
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

static bool hasDirectLeftRecursion(const Grammar& g) {
    for (const auto& nt : g.nonTerminalsOrder) {
        auto it = g.productions.find(nt);
        if (it == g.productions.end()) continue;
        for (const auto& prod : it->second) {
            if (!prod.isLambda() && prod.rhs[0].isNonTerminal() && prod.rhs[0].name == nt) {
                return true;
            }
        }
    }
    return false;
}

static Token makeTok(const string& name) {
    return Token(name, name, 1, 1);
}

// ---------------------------------------------------------------------------
// TEST 1: Direct Left Recursion
//   A -> A 'a' | 'b'
// ---------------------------------------------------------------------------
static void testDirectLeftRecursion() {
    cout << "\n=== TEST 1: DIRECT LEFT RECURSION ===" << endl;
    Grammar g;
    GrammarReader reader;
    assert(reader.parseContent("# A = A 'a' | 'b'\n", g));

    bool changed = GrammarTransform::transform(g);
    assert(changed);
    assert(!hasDirectLeftRecursion(g));

    GrammarTransform::writeGrammar(g, cout);

    FirstFollow ff(g);
    ParsingTable table = TableBuilder::build(g, ff);
    assert(table.isLL1 && table.conflicts.empty());

    ParserOptions opt;
    opt.errorStream = nullptr;
    Parser parser(g, table, opt);

    // Should accept "b", "ba", "baaa"
    assert(parser.parse(Parser::makeTokenSource({ makeTok("b") })).success);
    assert(parser.parse(Parser::makeTokenSource({ makeTok("b"), makeTok("a") })).success);
    assert(parser.parse(Parser::makeTokenSource({ makeTok("b"), makeTok("a"), makeTok("a"), makeTok("a") })).success);
    // Should reject "a"
    assert(!parser.parse(Parser::makeTokenSource({ makeTok("a") })).success);

    cout << " [PASS] Direct left recursion eliminated and parses cleanly." << endl;
}

// ---------------------------------------------------------------------------
// TEST 2: Indirect Left Recursion (Algorithm 4.19)
// ---------------------------------------------------------------------------
static void testIndirectLeftRecursion() {
    cout << "\n=== TEST 2: INDIRECT LEFT RECURSION ===" << endl;

    // 2a: Textbook Dragon Book grammar (verifies exact Algorithm 4.19 elimination)
    {
        Grammar g;
        GrammarReader reader;
        string cfg =
            "# S = A 'a' | 'b'\n"
            "# A = A 'c' | S 'd' | \\L\n";
        assert(reader.parseContent(cfg, g));

        bool changed = GrammarTransform::transform(g);
        assert(changed);
        assert(!hasDirectLeftRecursion(g));
        // A must no longer start with S (indirect recursion eliminated)
        for (const auto& prod : g.productions["A"]) {
            assert(prod.isLambda() || !prod.rhs[0].isNonTerminal() || prod.rhs[0].name != "S");
        }
        GrammarTransform::writeGrammar(g, cout);
    }

    // 2b: Indirect left recursion that yields a 0-conflict LL(1) grammar
    {
        Grammar g;
        GrammarReader reader;
        string cfg =
            "# E = T\n"
            "# T = E '+' 'num' | 'num'\n";
        assert(reader.parseContent(cfg, g));

        bool changed = GrammarTransform::transform(g);
        assert(changed);
        assert(!hasDirectLeftRecursion(g));
        GrammarTransform::writeGrammar(g, cout);

        FirstFollow ff(g);
        ParsingTable table = TableBuilder::build(g, ff);
        assert(table.isLL1 && table.conflicts.empty());

        ParserOptions opt;
        opt.errorStream = nullptr;
        Parser parser(g, table, opt);

        // Start symbol is E: accepts num, num + num, num + num + num
        assert(parser.parse(Parser::makeTokenSource({ makeTok("num") })).success);
        assert(parser.parse(Parser::makeTokenSource({ makeTok("num"), makeTok("+"), makeTok("num") })).success);
        assert(parser.parse(Parser::makeTokenSource({
            makeTok("num"), makeTok("+"), makeTok("num"), makeTok("+"), makeTok("num")
        })).success);
        assert(!parser.parse(Parser::makeTokenSource({ makeTok("+"), makeTok("num") })).success);
    }

    cout << " [PASS] Indirect left recursion eliminated cleanly." << endl;
}

// ---------------------------------------------------------------------------
// TEST 3: Multi-Level Left Factoring
//   S -> 'a' 'b' 'c' | 'a' 'b' 'd' | 'a' 'e' | 'f'
// ---------------------------------------------------------------------------
static void testMultiLevelLeftFactoring() {
    cout << "\n=== TEST 3: MULTI-LEVEL LEFT FACTORING ===" << endl;
    Grammar g;
    GrammarReader reader;
    string cfg = "# S = 'a' 'b' 'c' | 'a' 'b' 'd' | 'a' 'e' | 'f'\n";
    assert(reader.parseContent(cfg, g));

    bool changed = GrammarTransform::transform(g);
    assert(changed);

    GrammarTransform::writeGrammar(g, cout);

    FirstFollow ff(g);
    ParsingTable table = TableBuilder::build(g, ff);
    assert(table.isLL1 && table.conflicts.empty());

    ParserOptions opt;
    opt.errorStream = nullptr;
    Parser parser(g, table, opt);

    assert(parser.parse(Parser::makeTokenSource({ makeTok("a"), makeTok("b"), makeTok("c") })).success);
    assert(parser.parse(Parser::makeTokenSource({ makeTok("a"), makeTok("b"), makeTok("d") })).success);
    assert(parser.parse(Parser::makeTokenSource({ makeTok("a"), makeTok("e") })).success);
    assert(parser.parse(Parser::makeTokenSource({ makeTok("f") })).success);
    assert(!parser.parse(Parser::makeTokenSource({ makeTok("a"), makeTok("b") })).success);

    cout << " [PASS] Nested common prefixes left-factored into LL(1) grammar." << endl;
}

// ---------------------------------------------------------------------------
// TEST 4: Left Factoring with Optional Suffix (\L remainder)
//   S -> 'if' 'cond' 'then' 'stmt' | 'if' 'cond' 'then' 'stmt' 'else' 'stmt' | 'other'
// ---------------------------------------------------------------------------
static void testLeftFactoringWithLambda() {
    cout << "\n=== TEST 4: LEFT FACTORING WITH LAMBDA REMAINDER ===" << endl;
    Grammar g;
    GrammarReader reader;
    string cfg =
        "# S = 'if' 'cond' 'then' 'stmt'\n"
        "    | 'if' 'cond' 'then' 'stmt' 'else' 'stmt'\n"
        "    | 'other'\n";
    assert(reader.parseContent(cfg, g));

    bool changed = GrammarTransform::transform(g);
    assert(changed);

    GrammarTransform::writeGrammar(g, cout);

    FirstFollow ff(g);
    ParsingTable table = TableBuilder::build(g, ff);
    assert(table.isLL1 && table.conflicts.empty());

    ParserOptions opt;
    opt.errorStream = nullptr;
    Parser parser(g, table, opt);

    assert(parser.parse(Parser::makeTokenSource({ makeTok("if"), makeTok("cond"), makeTok("then"), makeTok("stmt") })).success);
    assert(parser.parse(Parser::makeTokenSource({ makeTok("if"), makeTok("cond"), makeTok("then"), makeTok("stmt"), makeTok("else"), makeTok("stmt") })).success);
    assert(parser.parse(Parser::makeTokenSource({ makeTok("other") })).success);

    cout << " [PASS] Left factoring with \\L remainder produces 0-conflict LL(1) table." << endl;
}

// ---------------------------------------------------------------------------
// TEST 5: End-to-End Raw Page 3 Java Grammar -> Auto-Transform -> LL(1) Parse
// ---------------------------------------------------------------------------
static void testRawJavaGrammarEndToEnd() {
    cout << "\n=== TEST 5: RAW PAGE 3 JAVA GRAMMAR END-TO-END ===" << endl;
    Grammar g;
    GrammarReader reader;
    assert(reader.parseFile(resolveTestPath("java_grammar_raw.txt"), g));

    // Before transform: must NOT be LL(1)
    {
        FirstFollow ffRaw(g);
        ParsingTable rawTable = TableBuilder::build(g, ffRaw);
        assert(!rawTable.isLL1);
        cout << "   Before transform: NOT LL(1) (" << rawTable.conflicts.size() << " conflicts)" << endl;
    }

    // Apply automatic left recursion elimination + left factoring
    bool changed = GrammarTransform::transform(g);
    assert(changed);
    assert(!hasDirectLeftRecursion(g));

    cout << "   Transformed Java CFG:\n";
    GrammarTransform::writeGrammar(g, cout);

    // Round-trip check: serialized output must be valid for GrammarReader
    ostringstream serialized;
    GrammarTransform::writeGrammar(g, serialized);
    Grammar reparsed;
    assert(reader.parseContent(serialized.str(), reparsed));

    // After transform: must be 100% LL(1) with 0 conflicts
    FirstFollow ff(g);
    ParsingTable table = TableBuilder::build(g, ff);
    if (!table.isLL1) {
        for (const auto& c : table.conflicts) cerr << "  Conflict: " << c << "\n";
    }
    assert(table.isLL1 && table.conflicts.empty());
    cout << "   After transform : LL(1) with 0 conflicts!" << endl;

    // Parse tests/phase2_test_if_else.java using Phase 1 Lexer + auto-transformed table
    RuleParser rp;
    auto rules = rp.parseFile(resolveTestPath("lexical_rules.txt"));
    assert(!rules.empty());
    DFA dfa = DFAMinimizer::minimize(DFABuilder::buildFromNFA(NFABuilder::buildCombinedNFA(rules)));

    ifstream progFile(resolveTestPath("phase2_test_if_else.java"));
    assert(progFile.is_open());
    stringstream buf;
    buf << progFile.rdbuf();

    LexicalAnalyzer lexer(dfa, buf.str());
    ParserOptions opt;
    opt.errorStream = &cerr;
    Parser parser(g, table, opt);
    ParseResult result = parser.parse(lexer);

    assert(result.success && result.errorCount == 0 && !lexer.hasErrors());
    cout << " [PASS] Raw Java grammar auto-transformed and parsed phase2_test_if_else.java ("
         << result.derivation.size() << " derivation steps, 0 errors)." << endl;
}

int main() {
    cout << "====================================================" << endl;
    cout << "   PHASE 2 - BONUS: GRAMMAR TRANSFORM TESTS         " << endl;
    cout << "====================================================" << endl;

    testDirectLeftRecursion();
    testIndirectLeftRecursion();
    testMultiLevelLeftFactoring();
    testLeftFactoringWithLambda();
    testRawJavaGrammarEndToEnd();

    cout << "\n====== ALL GRAMMAR TRANSFORM TESTS PASSED ======" << endl;
    return 0;
}
