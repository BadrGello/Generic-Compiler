#pragma once

#include <string>
#include <vector>
#include <map>
#include <set>
#include <sstream>

using namespace std;

// Kinds of symbols that can appear on a grammar production RHS or parser stack
enum class SymbolType {
    TERMINAL,     // Quoted token from lexer, e.g. "id", "num", "int", ";", "="
    NON_TERMINAL, // Grammar variable, e.g. "METHOD_BODY", "EXPRESSION"
    LAMBDA,       // Empty string \L (epsilon)
    END_MARKER    // End-of-input marker "$"
};

// A single grammar symbol (terminal, nonterminal, lambda, or $)
struct Symbol {
    SymbolType type;
    string name;

    Symbol(SymbolType t = SymbolType::TERMINAL, const string& n = "")
        : type(t), name(n) {}

    // Convenience factory helpers
    static Symbol terminal(const string& name)     { return Symbol(SymbolType::TERMINAL, name); }
    static Symbol nonTerminal(const string& name)  { return Symbol(SymbolType::NON_TERMINAL, name); }
    static Symbol lambda()                         { return Symbol(SymbolType::LAMBDA, "\\L"); }
    static Symbol endMarker()                      { return Symbol(SymbolType::END_MARKER, "$"); }

    bool isTerminal() const    { return type == SymbolType::TERMINAL; }
    bool isNonTerminal() const { return type == SymbolType::NON_TERMINAL; }
    bool isLambda() const      { return type == SymbolType::LAMBDA; }
    bool isEndMarker() const   { return type == SymbolType::END_MARKER; }

    bool operator==(const Symbol& other) const {
        return type == other.type && name == other.name;
    }

    bool operator!=(const Symbol& other) const {
        return !(*this == other);
    }

    // Ordering so Symbol can be stored in std::set or used as std::map key
    bool operator<(const Symbol& other) const {
        if (type != other.type) return static_cast<int>(type) < static_cast<int>(other.type);
        return name < other.name;
    }

    string toString() const {
        if (type == SymbolType::LAMBDA)     return "\\L";
        if (type == SymbolType::END_MARKER) return "$";
        if (type == SymbolType::TERMINAL)   return "'" + name + "'";
        return name;
    }
};

// A single CFG production: LHS -> RHS[0] RHS[1] ...
// Convention: an epsilon production has rhs = { Symbol::lambda() }
struct Production {
    string lhs;
    vector<Symbol> rhs;

    Production() = default;
    Production(const string& left, const vector<Symbol>& right)
        : lhs(left), rhs(right) {}

    bool isLambda() const {
        return rhs.empty() || (rhs.size() == 1 && rhs[0].isLambda());
    }

    bool operator==(const Production& other) const {
        return lhs == other.lhs && rhs == other.rhs;
    }

    string toString() const {
        ostringstream oss;
        oss << lhs << " -> ";
        if (isLambda()) {
            oss << "\\L";
        } else {
            for (size_t i = 0; i < rhs.size(); ++i) {
                if (i > 0) oss << " ";
                oss << rhs[i].toString();
            }
        }
        return oss.str();
    }
};

// Complete Context-Free Grammar representation shared across all Phase 2 modules
struct Grammar {
    string startSymbol;                         // First rule's LHS in the grammar file
    vector<string> nonTerminalsOrder;           // Nonterminals in appearance order
    set<string> nonTerminals;                   // All defined nonterminal names
    set<string> terminals;                      // All terminal names (excluding \L and $)
    map<string, vector<Production>> productions; // LHS -> list of alternative productions

    // Adds a nonterminal while preserving its first-seen order
    void addNonTerminal(const string& name) {
        if (nonTerminals.insert(name).second) {
            nonTerminalsOrder.push_back(name);
        }
    }

    // Adds a single production and registers its symbols
    void addProduction(const string& lhs, const vector<Symbol>& rhs) {
        if (startSymbol.empty()) {
            startSymbol = lhs;
        }
        addNonTerminal(lhs);
        for (const auto& sym : rhs) {
            if (sym.isTerminal()) {
                terminals.insert(sym.name);
            }
        }
        productions[lhs].emplace_back(lhs, rhs);
    }

    // Generates a unique helper nonterminal name (e.g. "EXPR_PRIME", "EXPR_PRIME2")
    string makeFreshNonTerminal(const string& base) const {
        string candidate = base + "_PRIME";
        int suffix = 2;
        while (nonTerminals.count(candidate)) {
            candidate = base + "_PRIME" + to_string(suffix++);
        }
        return candidate;
    }
};

// One cell M[NonTerminal, Terminal] in the LL(1) predictive parsing table
struct TableEntry {
    enum class Kind {
        EMPTY,      // Error entry (no move; panic recovery skips current input)
        PRODUCTION, // Expand top nonterminal using `production`
        SYNCH       // Synchronizing entry from FOLLOW(A) (panic recovery pops A)
    };

    Kind kind = Kind::EMPTY;
    Production production;

    static TableEntry emptyEntry() { return TableEntry(); }

    static TableEntry synchEntry() {
        TableEntry e;
        e.kind = Kind::SYNCH;
        return e;
    }

    static TableEntry productionEntry(const Production& prod) {
        TableEntry e;
        e.kind = Kind::PRODUCTION;
        e.production = prod;
        return e;
    }

    bool isEmpty() const      { return kind == Kind::EMPTY; }
    bool isSynch() const      { return kind == Kind::SYNCH; }
    bool isProduction() const { return kind == Kind::PRODUCTION; }

    string toString() const {
        if (kind == Kind::PRODUCTION) return production.toString();
        if (kind == Kind::SYNCH)      return "SYNCH";
        return "-";
    }
};

// Full LL(1) Predictive Parsing Table built by TableBuilder and consumed by Parser
struct ParsingTable {
    vector<string> nonTerminals; // Row headers
    vector<string> terminals;    // Column headers (includes "$")

    // cells[nonTerminal][terminalName] -> TableEntry
    map<string, map<string, TableEntry>> cells;

    bool isLL1 = true;           // False if any cell had multiple conflicting productions
    vector<string> conflicts;    // Human-readable descriptions of LL(1) conflicts

    const TableEntry& get(const string& nonTerminal, const string& terminal) const {
        static const TableEntry defaultEmpty;
        auto rowIt = cells.find(nonTerminal);
        if (rowIt == cells.end()) return defaultEmpty;
        auto colIt = rowIt->second.find(terminal);
        if (colIt == rowIt->second.end()) return defaultEmpty;
        return colIt->second;
    }
};
