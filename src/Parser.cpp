#include "../include/Parser.h"
#include <fstream>
#include <memory>
#include <sstream>

Parser::Parser(const Grammar& g, const ParsingTable& t, const ParserOptions& opts)
    : grammar(g), table(t), options(opts) {}

// ---------------------------------------------------------------------------
// Lexer adapter
// ---------------------------------------------------------------------------

string Parser::baseTerminal(const Token& tok) {
    if (tok.tokenClass == "EOF")    return "$";   // end of input marker
    if (tok.tokenClass == "assign") return "=";   // Phase 1 calls '=' "assign"
    return tok.tokenClass;
}

bool Parser::matchesTerminal(const string& terminalName, const Token& tok) {
    if (terminalName == baseTerminal(tok)) return true;
    // Phase 1 gives '+' and '-' the class "addop"; the grammar uses 'addop' for binary
    // operators and the literal '+' / '-' for SIGN, so an addop token must match both.
    if (tok.tokenClass == "addop" && terminalName == tok.attributeValue) return true;
    return false;
}

string Parser::lookupColumn(const ParsingTable& table, const string& nonTerminal, const Token& tok) {
    string base = baseTerminal(tok);
    vector<string> candidates = { base };
    if (tok.tokenClass == "addop" && !tok.attributeValue.empty() && tok.attributeValue != base) {
        candidates.push_back(tok.attributeValue);   // "+" or "-"
    }

    for (const auto& c : candidates) {
        if (table.get(nonTerminal, c).isProduction()) return c;
    }
    for (const auto& c : candidates) {
        if (table.get(nonTerminal, c).isSynch()) return c;
    }
    return base;   // empty cell
}

Parser::TokenSource Parser::makeTokenSource(const vector<Token>& tokens) {
    auto list = make_shared<vector<Token>>(tokens);
    auto pos = make_shared<size_t>(0);
    return [list, pos]() -> Token {
        if (*pos < list->size()) return (*list)[(*pos)++];
        int line = list->empty() ? 1 : list->back().line;
        int col  = list->empty() ? 1 : list->back().column + 1;
        return Token("EOF", "", line, col);
    };
}

// ---------------------------------------------------------------------------
// Message helpers
// ---------------------------------------------------------------------------

string Parser::describeLookahead(const Token& tok) const {
    if (tok.isEOF()) return "end of file";
    string text = tok.attributeValue.empty() ? tok.tokenClass : tok.attributeValue;
    return "'" + text + "'";
}

string Parser::where(const Token& tok) const {
    ostringstream oss;
    oss << "Syntax Error (line " << tok.line << ", col " << tok.column << "): ";
    return oss.str();
}

// ---------------------------------------------------------------------------
// Predictive parsing driver
// ---------------------------------------------------------------------------

ParseResult Parser::parse(LexicalAnalyzer& lexer) {
    return parse(TokenSource([&lexer]() { return lexer.getNextToken(); }));
}

ParseResult Parser::parse(const TokenSource& nextToken) {
    ParseResult result;

    auto report = [&](const string& msg) {
        result.errors.push_back(msg);
        result.errorCount++;
        if (options.errorStream) *options.errorStream << msg << "\n";
    };

    if (!table.isLL1) {
        report("Cannot parse: the grammar is not LL(1) (see the table conflicts).");
        result.aborted = true;
        return result;
    }

    // Parse stack: back() is the top.  Bottom is always '$'.
    vector<Symbol> stack;
    stack.push_back(Symbol::endMarker());
    stack.push_back(Symbol::nonTerminal(grammar.startSymbol));

    // Terminals already matched; together with the stack it forms the sentential form.
    vector<string> matched;

    auto emitSententialForm = [&]() {
        ostringstream line;
        bool first = true;
        for (const auto& m : matched) {
            if (!first) line << " ";
            line << m;
            first = false;
        }
        for (size_t i = stack.size(); i-- > 0; ) {   // top -> bottom
            if (stack[i].isEndMarker()) continue;
            if (!first) line << " ";
            line << stack[i].name;
            first = false;
        }
        result.derivation.push_back(first ? string("\\L") : line.str());
    };

    emitSententialForm();                 // the start symbol alone
    Token look = nextToken();
    size_t steps = 0;

    while (true) {
        if (++steps > options.maxSteps) {
            report(where(look) + "Parser stopped: step limit exceeded (is the grammar left-recursive?)");
            result.aborted = true;
            break;
        }

        Symbol top = stack.back();

        // ---- Bottom of the stack ----
        if (top.isEndMarker()) {
            if (look.isEOF()) break;      // ACCEPT (error count decides success below)
            report(where(look) + "Unexpected " + describeLookahead(look) +
                   " after the end of the program (skipped)");
            look = nextToken();
            continue;
        }

        // ---- Terminal on top ----
        if (top.isTerminal()) {
            if (matchesTerminal(top.name, look)) {
                matched.push_back(options.showLexemes && !look.attributeValue.empty()
                                      ? look.attributeValue : top.name);
                stack.pop_back();
                look = nextToken();
            } else {
                // Panic mode, case 1: pretend the missing terminal was there
                report(where(look) + "Missing '" + top.name + "' (inserted), found " +
                       describeLookahead(look));
                matched.push_back(top.name);
                stack.pop_back();         // input is NOT advanced
            }
            continue;
        }

        // ---- Nonterminal on top ----
        if (top.isNonTerminal()) {
            string column = lookupColumn(table, top.name, look);
            const TableEntry& entry = table.get(top.name, column);

            if (entry.isProduction()) {
                stack.pop_back();
                const Production& p = entry.production;
                if (!p.isLambda()) {
                    for (size_t i = p.rhs.size(); i-- > 0; ) {
                        if (p.rhs[i].isLambda()) continue;
                        stack.push_back(p.rhs[i]);
                    }
                }
                emitSententialForm();
            } else if (entry.isSynch()) {
                // Panic mode, case 3: synchronizing token (in FOLLOW(A)) -> give up on A
                report(where(look) + "Unexpected " + describeLookahead(look) +
                       " while parsing " + top.name + " (popping " + top.name + ")");
                stack.pop_back();         // input is NOT advanced
            } else {
                // Panic mode, case 2: empty cell
                if (look.isEOF()) {
                    // Cannot skip past EOF: drop the nonterminal instead (guarantees termination)
                    report(where(look) + "Unexpected end of file while parsing " + top.name +
                           " (popping " + top.name + ")");
                    stack.pop_back();
                } else {
                    report(where(look) + "Unexpected " + describeLookahead(look) +
                           " while parsing " + top.name + " (skipped)");
                    look = nextToken();   // skip the offending token
                }
            }
            continue;
        }

        // Lambda / anything unexpected on the stack: just drop it
        stack.pop_back();
    }

    result.success = (result.errorCount == 0) && !result.aborted;
    return result;
}

bool Parser::writeDerivationFile(const ParseResult& result, const string& path) {
    ofstream out(path);
    if (!out.is_open()) return false;
    for (const auto& line : result.derivation) out << line << "\n";
    return true;
}