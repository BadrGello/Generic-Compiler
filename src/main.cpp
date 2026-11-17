#include "../include/RuleParser.h"
#include "../include/NFABuilder.h"
#include "../include/DFABuilder.h"
#include "../include/DFAMinimizer.h"
#include "../include/LexicalAnalyzer.h"
#include <iostream>
#include <fstream>
#include <sstream>

using namespace std;

// Resolves file paths reliably whether running from project root, build/, or subdirectories
string resolveInputPath(const string& path) {
    // 1. If running from build/, check the source folder (../tests/...) first
    string parentCandidate = "../" + path;
    if (ifstream(parentCandidate).is_open()) {
        return parentCandidate;
    }
    // 2. Check direct path as given (e.g. tests/sample_program.java from repo root)
    if (ifstream(path).is_open()) {
        return path;
    }
    // 3. Fallback: check filename only in current directory
    size_t lastSlash = path.find_last_of("/\\");
    if (lastSlash != string::npos) {
        string base = path.substr(lastSlash + 1);
        if (ifstream(base).is_open()) {
            return base;
        }
    }
    return path;
}

int main(int argc, char* argv[]) {
    // Usage: ./lexer_generator [rules_file] [input_program] [output_tokens] [output_table]
    // Or convenient single argument: ./lexer_generator [input_program.java]
    string rulesPath = "tests/lexical_rules.txt";
    string programPath = "tests/sample_program.java";
    string outputTokensPath = "output_tokens.txt";
    string outputTablePath = "minimal_dfa_table.txt";

    if (argc == 2) {
        string arg1 = argv[1];
        // If single argument ends in .java, treat it directly as the input program file
        if (arg1.length() >= 5 && arg1.substr(arg1.length() - 5) == ".java") {
            programPath = arg1;
        } else {
            rulesPath = arg1;
        }
    } else if (argc > 2) {
        rulesPath = argv[1];
        programPath = argv[2];
        if (argc > 3) outputTokensPath = argv[3];
        if (argc > 4) outputTablePath = argv[4];
    }

    rulesPath = resolveInputPath(rulesPath);
    programPath = resolveInputPath(programPath);

    cout << "========================================================\n";
    cout << "       LEXICAL ANALYZER GENERATOR                       \n";
    cout << "========================================================\n";
    cout << "1. Parsing lexical rules from: " << rulesPath << "\n";

    RuleParser parser;
    vector<TokenRule> rules = parser.parseFile(rulesPath);
    if (rules.empty()) {
        cerr << "Error: No token rules loaded from " << rulesPath << ". Exiting.\n";
        return 1;
    }
    cout << "   -> Loaded " << rules.size() << " token rules.\n";

    cout << "2. Constructing Combined NFA (Thompson's)...\n";
    NFA nfa = NFABuilder::buildCombinedNFA(rules);
    cout << "   -> Combined NFA states: " << nfa.numStates() << "\n";

    cout << "3. Converting NFA to DFA (Subset Construction)...\n";
    DFA dfa = DFABuilder::buildFromNFA(nfa);
    cout << "   -> DFA states: " << dfa.numStates() << "\n";

    cout << "4. Minimizing DFA (Partition Refinement)...\n";
    DFA minimalDfa = DFAMinimizer::minimize(dfa);
    cout << "   -> Minimal DFA states: " << minimalDfa.numStates() << "\n";

    cout << "5. Emitting minimal DFA transition table to: " << outputTablePath << "\n";
    if (!minimalDfa.saveTransitionTableText(outputTablePath)) {
        cerr << "Warning: Could not save transition table to " << outputTablePath << "\n";
    } else {
        cout << "   -> Transition table saved successfully.\n";
    }

    // Also export CSV format
    string csvPath = "minimal_dfa_table.csv";
    size_t dotPos = outputTablePath.find_last_of('.');
    if (dotPos != string::npos) {
        csvPath = outputTablePath.substr(0, dotPos) + ".csv";
    }
    minimalDfa.saveTransitionTableCSV(csvPath);

    cout << "6. Reading input program from: " << programPath << "\n";
    ifstream progFile(programPath);
    if (!progFile.is_open()) {
        cerr << "Error: Could not open program file: " << programPath << "\n";
        return 1;
    }
    stringstream buffer;
    buffer << progFile.rdbuf();
    string sourceCode = buffer.str();

    cout << "7. Running Lexical Analyzer Simulation...\n";
    LexicalAnalyzer lexer(minimalDfa, sourceCode);
    vector<Token> tokens = lexer.tokenizeAll();

    cout << "8. Emitting recognized token classes to: " << outputTokensPath << "\n";
    ofstream tokensOut(outputTokensPath);
    if (!tokensOut.is_open()) {
        cerr << "Error: Could not open output tokens file: " << outputTokensPath << "\n";
        return 1;
    }

    for (const auto& token : tokens) {
        tokensOut << token.tokenClass << "\n";
    }
    tokensOut.close();
    cout << "   -> Emitted " << tokens.size() << " tokens (one per line).\n";

    // Display Symbol Table
    cout << "\n";
    lexer.getSymbolTable().print(cout);

    if (lexer.hasErrors()) {
        cout << "\nWarnings/Errors encountered during scanning (" << lexer.getErrors().size() << "):\n";
        for (const auto& err : lexer.getErrors()) {
            cout << "  " << err << "\n";
        }
    } else {
        cout << "\nScanning completed with 0 lexical errors.\n";
    }

    cout << "========================================================\n";
    cout << "GENERATION & ANALYSIS COMPLETED SUCCESSFULLY\n";
    cout << "========================================================\n";

    return 0;
}
