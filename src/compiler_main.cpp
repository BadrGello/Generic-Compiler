#include "../include/RuleParser.h"
#include "../include/NFABuilder.h"
#include "../include/DFABuilder.h"
#include "../include/DFAMinimizer.h"
#include "../include/LexicalAnalyzer.h"
#include "../include/GrammarReader.h"
#include "../include/GrammarTransform.h"
#include "../include/FirstFollow.h"
#include "../include/TableBuilder.h"
#include "../include/Parser.h"

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

// Resolves file paths reliably whether running from project root, build/, or subdirectories
static string resolveInputPath(const string& path) {
    if (ifstream(path).is_open()) {
        return path;
    }
    string parentCandidate = "../" + path;
    if (ifstream(parentCandidate).is_open()) {
        return parentCandidate;
    }
    size_t lastSlash = path.find_last_of("/\\");
    if (lastSlash != string::npos) {
        string base = path.substr(lastSlash + 1);
        if (ifstream(base).is_open()) {
            return base;
        }
    }
    return path;
}

static void printUsage(const char* progName) {
    cout << "Usage:\n"
         << "  " << progName << " [lexical_rules] [grammar_file] [program_file] [output_prefix] [--transform] [--lexemes]\n\n"
         << "Defaults:\n"
         << "  lexical_rules : tests/lexical_rules.txt\n"
         << "  grammar_file  : tests/java_grammar.txt\n"
         << "  program_file  : tests/phase2_test_if_else.java\n"
         << "  output_prefix : (current directory)\n\n"
         << "Options:\n"
         << "  --transform   : Automatically eliminate left recursion and left-factor the grammar (Bonus)\n"
         << "  --lexemes     : Show actual lexemes (e.g. 'x', '5') instead of terminal names in derivation\n"
         << "  -h, --help    : Show this help message\n";
}

int main(int argc, char* argv[]) {
    string rulesPath = "tests/lexical_rules.txt";
    string grammarPath = "tests/java_grammar.txt";
    string programPath = "tests/phase2_test_if_else.java";
    string outputPrefix = "";
    bool showLexemes = false;
    bool applyTransform = false;

    vector<string> positional;
    for (int i = 1; i < argc; ++i) {
        string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "--lexemes") {
            showLexemes = true;
        } else if (arg == "--transform") {
            applyTransform = true;
        } else {
            positional.push_back(arg);
        }
    }

    if (positional.size() >= 1) rulesPath = positional[0];
    if (positional.size() >= 2) grammarPath = positional[1];
    if (positional.size() >= 3) programPath = positional[2];
    if (positional.size() >= 4) outputPrefix = positional[3];

    // If outputPrefix is given and doesn't end with '/' or '\', append '_'
    string prefix = outputPrefix;
    if (!prefix.empty() && prefix.back() != '/' && prefix.back() != '\\' && prefix.back() != '_') {
        prefix += "_";
    }

    string dfaTableTextPath = prefix + "minimal_dfa_table.txt";
    string dfaTableCsvPath  = prefix + "minimal_dfa_table.csv";
    string parsingTableBase = prefix + "parsing_table";
    string firstFollowPath  = prefix + "first_follow.txt";
    string derivationPath   = prefix + "derivation.txt";
    string tokensPath       = prefix + "output_tokens.txt";

    rulesPath   = resolveInputPath(rulesPath);
    grammarPath = resolveInputPath(grammarPath);
    programPath = resolveInputPath(programPath);

    cout << "========================================================\n";
    cout << "     GENERIC COMPILER - PHASE 1 & PHASE 2 PIPELINE      \n";
    cout << "========================================================\n";

    // -----------------------------------------------------------------------
    // PHASE 1: Lexical Analyzer Generator (Rules -> NFA -> DFA -> Minimal DFA)
    // -----------------------------------------------------------------------
    cout << "[Phase 1] Parsing lexical rules from: " << rulesPath << "\n";
    RuleParser ruleParser;
    vector<TokenRule> rules = ruleParser.parseFile(rulesPath);
    if (rules.empty()) {
        cerr << "Error: No token rules loaded from " << rulesPath << ".\n";
        return 1;
    }
    cout << "   -> Loaded " << rules.size() << " token rules.\n";

    NFA nfa = NFABuilder::buildCombinedNFA(rules);
    DFA dfa = DFABuilder::buildFromNFA(nfa);
    DFA minimalDfa = DFAMinimizer::minimize(dfa);
    cout << "   -> NFA states: " << nfa.numStates()
         << " | DFA states: " << dfa.numStates()
         << " | Minimal DFA states: " << minimalDfa.numStates() << "\n";

    minimalDfa.saveTransitionTableText(dfaTableTextPath);
    minimalDfa.saveTransitionTableCSV(dfaTableCsvPath);
    cout << "   -> Saved minimal DFA table to: " << dfaTableTextPath << " & " << dfaTableCsvPath << "\n";

    // -----------------------------------------------------------------------
    // PHASE 2: Parser Generator (CFG -> FIRST/FOLLOW -> LL(1) Parsing Table)
    // -----------------------------------------------------------------------
    cout << "\n[Phase 2] Reading CFG from: " << grammarPath << "\n";
    Grammar grammar;
    GrammarReader grammarReader(&cerr);
    if (!grammarReader.parseFile(grammarPath, grammar)) {
        cerr << "Error: Failed to parse grammar file (" << grammarReader.getErrors().size()
             << " error(s)). Exiting.\n";
        return 1;
    }
    cout << "   -> Start symbol: " << grammar.startSymbol
         << " | Nonterminals: " << grammar.nonTerminals.size()
         << " | Terminals: " << grammar.terminals.size() << "\n";

    if (applyTransform) {
        cout << "[Phase 2 - Bonus] Eliminating left recursion & performing left factoring...\n";
        bool modified = GrammarTransform::transform(grammar);
        string transformedPath = prefix + "transformed_grammar.txt";
        if (GrammarTransform::saveGrammarFile(grammar, transformedPath)) {
            cout << "   -> " << (modified ? "Grammar transformed" : "Grammar already clean")
                 << " (Nonterminals: " << grammar.nonTerminals.size()
                 << "). Saved to: " << transformedPath << "\n";
        }
    }

    cout << "[Phase 2] Computing FIRST and FOLLOW sets...\n";
    FirstFollow ff(grammar);
    {
        ofstream ffOut(firstFollowPath);
        if (ffOut.is_open()) {
            ff.print(ffOut);
            cout << "   -> Saved FIRST/FOLLOW sets to: " << firstFollowPath << "\n";
        }
    }

    cout << "[Phase 2] Building LL(1) Predictive Parsing Table...\n";
    ParsingTable table = TableBuilder::build(grammar, ff);
    if (TableBuilder::exportFiles(table, parsingTableBase)) {
        cout << "   -> Saved predictive parsing table to: "
             << parsingTableBase << ".txt & " << parsingTableBase << ".csv\n";
    } else {
        cerr << "Warning: Could not export parsing table to " << parsingTableBase << ".*\n";
    }

    if (!table.isLL1) {
        cerr << "\nError: Input grammar is NOT LL(1)! Found " << table.conflicts.size() << " conflict(s):\n";
        for (const auto& conflict : table.conflicts) {
            cerr << "  - " << conflict << "\n";
        }
        cerr << "Aborting parsing. See " << parsingTableBase << ".txt for details.\n";
        return 1;
    }
    cout << "   -> Grammar is LL(1) (0 conflicts).\n";

    // -----------------------------------------------------------------------
    // COMBINED EXECUTION: Parser pulls tokens on-demand via lexer.getNextToken()
    // -----------------------------------------------------------------------
    cout << "\n[Parse] Reading source program from: " << programPath << "\n";
    ifstream progFile(programPath);
    if (!progFile.is_open()) {
        cerr << "Error: Could not open program file: " << programPath << "\n";
        return 1;
    }
    stringstream buffer;
    buffer << progFile.rdbuf();
    string sourceCode = buffer.str();

    LexicalAnalyzer lexer(minimalDfa, sourceCode);
    vector<Token> streamedTokens;

    ParserOptions parserOpts;
    parserOpts.showLexemes = showLexemes;
    parserOpts.errorStream = &cerr;

    Parser parser(grammar, table, parserOpts);
    cout << "[Parse] Running top-down predictive parser (pulling tokens via getNextToken())...\n";

    // Pull each token on demand from Phase 1 lexer and record it for output_tokens.txt
    ParseResult result = parser.parse([&lexer, &streamedTokens]() -> Token {
        Token tok = lexer.getNextToken();
        if (!tok.isEOF()) {
            streamedTokens.push_back(tok);
        }
        return tok;
    });

    // Save token stream pulled during parsing
    {
        ofstream tokensOut(tokensPath);
        if (tokensOut.is_open()) {
            for (const auto& tok : streamedTokens) {
                tokensOut << tok.tokenClass << "\n";
            }
            cout << "   -> Saved " << streamedTokens.size() << " streamed tokens to: " << tokensPath << "\n";
        }
    }

    // Save leftmost derivation sententials
    if (Parser::writeDerivationFile(result, derivationPath)) {
        cout << "   -> Saved leftmost derivation (" << result.derivation.size()
             << " sentential forms) to: " << derivationPath << "\n";
    } else {
        cerr << "Warning: Could not save derivation file to " << derivationPath << "\n";
    }

    // Print Symbol Table
    cout << "\n";
    lexer.getSymbolTable().print(cout);

    // Report summary
    cout << "\n========================================================\n";
    cout << "Lexical errors : " << lexer.getErrors().size() << "\n";
    cout << "Syntax errors  : " << result.errorCount << "\n";
    if (result.success && !lexer.hasErrors()) {
        cout << "STATUS: PARSING SUCCEEDED WITH 0 ERRORS\n";
    } else if (!result.aborted) {
        cout << "STATUS: PARSING COMPLETED WITH ERROR RECOVERY\n";
    } else {
        cout << "STATUS: PARSING ABORTED\n";
    }
    cout << "========================================================\n";

    return (result.success && !lexer.hasErrors()) ? 0 : 1;
}
