#include "../include/GrammarReader.h"
#include <fstream>
#include <sstream>
#include <cctype>

using namespace std;

GrammarReader::GrammarReader(ostream* errStream) : errorStream(errStream) {}

void GrammarReader::reportError(const string& msg) {
    errors.push_back(msg);
    if (errorStream) {
        *errorStream << msg << "\n";
    }
}

string GrammarReader::trim(const string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, last - first + 1);
}

// Strips UTF-8 BOM and converts UTF-8 curly single quotes (‘ / ’) to ASCII '
string GrammarReader::normalizeInput(const string& content) {
    string clean = content;

    // Strip UTF-8 BOM if present
    if (clean.size() >= 3 &&
        static_cast<unsigned char>(clean[0]) == 0xEF &&
        static_cast<unsigned char>(clean[1]) == 0xBB &&
        static_cast<unsigned char>(clean[2]) == 0xBF) {
        clean.erase(0, 3);
    }

    string out;
    out.reserve(clean.size());
    for (size_t i = 0; i < clean.size(); ++i) {
        unsigned char b0 = static_cast<unsigned char>(clean[i]);
        // UTF-8 E2 80 98 (‘) or E2 80 99 (’)
        if (b0 == 0xE2 && i + 2 < clean.size()) {
            unsigned char b1 = static_cast<unsigned char>(clean[i + 1]);
            unsigned char b2 = static_cast<unsigned char>(clean[i + 2]);
            if (b1 == 0x80 && (b2 == 0x98 || b2 == 0x99)) {
                out.push_back('\'');
                i += 2;
                continue;
            }
        }
        out.push_back(clean[i]);
    }
    return out;
}

bool GrammarReader::parseFile(const string& filePath, Grammar& outGrammar) {
    errors.clear();
    outGrammar = Grammar();

    ifstream file(filePath);
    if (!file.is_open()) {
        reportError("Error: Could not open grammar file: " + filePath);
        return false;
    }

    stringstream buffer;
    buffer << file.rdbuf();
    return parseContent(buffer.str(), outGrammar);
}

bool GrammarReader::groupRules(const string& content, vector<pair<int, string>>& outRules) {
    stringstream ss(content);
    string line;
    int lineNum = 0;
    bool ok = true;

    while (getline(ss, line)) {
        lineNum++;
        string trimmed = trim(line);
        if (trimmed.empty()) continue;

        if (trimmed[0] == '#') {
            outRules.push_back({lineNum, trimmed});
        } else {
            if (outRules.empty()) {
                reportError("Grammar Error (line " + to_string(lineNum) +
                            "): Rule must start with '#': " + trimmed);
                ok = false;
            } else {
                // Continuation of previous rule (e.g. '| IF', '| WHILE')
                outRules.back().second += " " + trimmed;
            }
        }
    }

    return ok;
}

bool GrammarReader::splitAlternatives(const string& rhs, int lineNum, const string& lhs,
                                      vector<string>& outAlts) {
    outAlts.clear();
    string current;
    bool inQuotes = false;

    for (size_t i = 0; i < rhs.size(); ++i) {
        char c = rhs[i];

        if (inQuotes) {
            current.push_back(c);
            if (c == '\\' && i + 1 < rhs.size()) {
                // Preserve escaped character inside quotes so \' does not close quotes
                current.push_back(rhs[++i]);
            } else if (c == '\'') {
                inQuotes = false;
            }
        } else {
            if (c == '\\' && i + 1 < rhs.size()) {
                // Keep escaped char (e.g. \L or \|) together outside quotes
                current.push_back(c);
                current.push_back(rhs[++i]);
            } else if (c == '\'') {
                inQuotes = true;
                current.push_back(c);
            } else if (c == '|') {
                outAlts.push_back(trim(current));
                current.clear();
            } else {
                current.push_back(c);
            }
        }
    }

    if (inQuotes) {
        reportError("Grammar Error (line " + to_string(lineNum) +
                    "): Unclosed single quote in rule '" + lhs + "'.");
        return false;
    }

    outAlts.push_back(trim(current));
    return true;
}

bool GrammarReader::tokenizeAlternative(const string& alt, int lineNum, const string& lhs,
                                        vector<Symbol>& outSymbols) {
    outSymbols.clear();
    if (alt.empty()) {
        reportError("Grammar Error (line " + to_string(lineNum) +
                    "): Empty production alternative in rule '" + lhs + "'.");
        return false;
    }

    for (size_t i = 0; i < alt.size(); ++i) {
        char c = alt[i];

        if (isspace(static_cast<unsigned char>(c))) {
            continue;
        }

        if (c == '\'') {
            // Quoted terminal: '...'
            i++; // skip opening quote
            string term;
            bool closed = false;

            while (i < alt.size()) {
                if (alt[i] == '\\' && i + 1 < alt.size()) {
                    term.push_back(alt[i + 1]);
                    i += 2;
                } else if (alt[i] == '\'') {
                    closed = true;
                    break;
                } else {
                    term.push_back(alt[i]);
                    i++;
                }
            }

            if (!closed) {
                reportError("Grammar Error (line " + to_string(lineNum) +
                            "): Unclosed single quote in rule '" + lhs + "'.");
                return false;
            }
            if (term.empty()) {
                reportError("Grammar Error (line " + to_string(lineNum) +
                            "): Empty quoted terminal '' in rule '" + lhs + "'.");
                return false;
            }

            outSymbols.push_back(Symbol::terminal(term));
        } else if (c == '\\') {
            if (i + 1 >= alt.size()) {
                reportError("Grammar Error (line " + to_string(lineNum) +
                            "): Trailing '\\' in rule '" + lhs + "'.");
                return false;
            }
            char nextC = alt[i + 1];
            if (nextC == 'L') {
                outSymbols.push_back(Symbol::lambda());
            } else {
                // Escaped reserved character outside quotes (e.g. \| or \=)
                outSymbols.push_back(Symbol::terminal(string(1, nextC)));
            }
            i++;
        } else {
            // Unquoted word -> Nonterminal symbol
            string nonTerm;
            while (i < alt.size() &&
                   !isspace(static_cast<unsigned char>(alt[i])) &&
                   alt[i] != '\'' &&
                   alt[i] != '\\') {
                nonTerm.push_back(alt[i]);
                i++;
            }
            i--; // step back so outer loop increment lands cleanly
            outSymbols.push_back(Symbol::nonTerminal(nonTerm));
        }
    }

    if (outSymbols.empty()) {
        reportError("Grammar Error (line " + to_string(lineNum) +
                    "): Empty production alternative in rule '" + lhs + "'.");
        return false;
    }

    // If \L appears alongside real symbols in one alternative, drop the redundant \L
    if (outSymbols.size() > 1) {
        vector<Symbol> filtered;
        for (const auto& sym : outSymbols) {
            if (!sym.isLambda()) {
                filtered.push_back(sym);
            }
        }
        outSymbols = filtered.empty() ? vector<Symbol>{Symbol::lambda()} : filtered;
    }

    return true;
}

bool GrammarReader::validateGrammar(const Grammar& grammar, vector<string>& outErrors) {
    bool valid = true;

    if (grammar.productions.empty()) {
        outErrors.push_back("Grammar Validation Error: Grammar contains no rules.");
        return false;
    }

    for (const string& nt : grammar.nonTerminalsOrder) {
        auto it = grammar.productions.find(nt);
        if (it == grammar.productions.end() || it->second.empty()) {
            outErrors.push_back("Grammar Validation Error: Nonterminal '" + nt + "' has no productions.");
            valid = false;
            continue;
        }

        for (const auto& prod : it->second) {
            for (const auto& sym : prod.rhs) {
                if (sym.isNonTerminal() && grammar.productions.find(sym.name) == grammar.productions.end()) {
                    outErrors.push_back("Grammar Validation Error: Undefined nonterminal '" +
                                        sym.name + "' used in production '" + prod.toString() + "'.");
                    valid = false;
                }
            }
        }
    }

    return valid;
}

bool GrammarReader::parseContent(const string& content, Grammar& outGrammar) {
    errors.clear();
    outGrammar = Grammar();

    string normalized = normalizeInput(content);
    vector<pair<int, string>> rawRules;
    bool groupedOk = groupRules(normalized, rawRules);

    if (rawRules.empty()) {
        if (groupedOk) {
            reportError("Grammar Error: Grammar input is empty (no '#' rules found).");
        }
        return false;
    }

    bool parseOk = groupedOk;

    for (const auto& entry : rawRules) {
        int lineNum = entry.first;
        // Strip leading '#'
        string body = trim(entry.second.substr(1));

        // Find separator '=' between LHS and RHS
        size_t eqPos = body.find('=');

        if (eqPos == string::npos) {
            reportError("Grammar Error (line " + to_string(lineNum) +
                        "): Missing '=' separator in rule '# " + body + "'.");
            parseOk = false;
            continue;
        }

        string lhs = trim(body.substr(0, eqPos));
        string rhs = trim(body.substr(eqPos + 1));

        if (lhs.empty()) {
            reportError("Grammar Error (line " + to_string(lineNum) +
                        "): Empty LHS before '='.");
            parseOk = false;
            continue;
        }

        bool hasSpaces = false;
        for (char c : lhs) {
            if (isspace(static_cast<unsigned char>(c))) {
                hasSpaces = true;
                break;
            }
        }
        bool hasQuote = (lhs.find('\'') != string::npos);

        if (hasSpaces && hasQuote) {
            // e.g. "# A 'id' '='" where the only '=' was inside quotes on the RHS
            reportError("Grammar Error (line " + to_string(lineNum) +
                        "): Missing '=' separator in rule '# " + body + "'.");
            parseOk = false;
            continue;
        }
        if (hasQuote) {
            reportError("Grammar Error (line " + to_string(lineNum) +
                        "): Invalid nonterminal '" + lhs + "' (quotes are reserved for terminals; use _PRIME).");
            parseOk = false;
            continue;
        }
        if (hasSpaces) {
            reportError("Grammar Error (line " + to_string(lineNum) +
                        "): Invalid LHS '" + lhs + "' (cannot contain spaces).");
            parseOk = false;
            continue;
        }

        if (rhs.empty()) {
            reportError("Grammar Error (line " + to_string(lineNum) +
                        "): Empty RHS in rule '" + lhs + "'.");
            parseOk = false;
            continue;
        }

        vector<string> alternatives;
        if (!splitAlternatives(rhs, lineNum, lhs, alternatives)) {
            parseOk = false;
            continue;
        }

        for (const auto& alt : alternatives) {
            vector<Symbol> symbols;
            if (!tokenizeAlternative(alt, lineNum, lhs, symbols)) {
                parseOk = false;
                continue;
            }
            outGrammar.addProduction(lhs, symbols);
        }
    }

    vector<string> validationErrors;
    if (!validateGrammar(outGrammar, validationErrors)) {
        for (const auto& err : validationErrors) {
            reportError(err);
        }
        parseOk = false;
    }

    return parseOk && errors.empty();
}
