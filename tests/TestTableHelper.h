#pragma once
// ---------------------------------------------------------------------------
// TEMPORARY stand-in for Member 2's FirstFollow + TableBuilder.
// It exists only so test_parser.cpp can run on the real Java grammar before
// Member 2 merges. Once TableBuilder is on main, replace the call to
// buildTableForTests(g) in test_parser.cpp with the real TableBuilder call
// and delete this file.
// ---------------------------------------------------------------------------
#include "../include/Grammar.h"

inline ParsingTable buildTableForTests(const Grammar& g) {
    map<string, set<string>> first, follow;   // "\\L" marks nullable
    auto firstOfSeq = [&](const vector<Symbol>& seq) {
        set<string> out; bool allNullable = true;
        for (const auto& s : seq) {
            if (s.isLambda()) continue;
            if (s.isTerminal()) { out.insert(s.name); allNullable = false; break; }
            for (const auto& x : first[s.name]) if (x != "\\L") out.insert(x);
            if (!first[s.name].count("\\L")) { allNullable = false; break; }
        }
        if (allNullable) out.insert("\\L");
        return out;
    };
    for (bool changed = true; changed; ) {
        changed = false;
        for (const auto& nt : g.nonTerminalsOrder)
            for (const auto& p : g.productions.at(nt))
                for (const auto& x : firstOfSeq(p.rhs))
                    changed |= first[nt].insert(x).second;
    }
    follow[g.startSymbol].insert("$");
    for (bool changed = true; changed; ) {
        changed = false;
        for (const auto& nt : g.nonTerminalsOrder)
            for (const auto& p : g.productions.at(nt))
                for (size_t i = 0; i < p.rhs.size(); ++i) {
                    if (!p.rhs[i].isNonTerminal()) continue;
                    vector<Symbol> beta(p.rhs.begin() + i + 1, p.rhs.end());
                    auto fb = firstOfSeq(beta);
                    for (const auto& x : fb) if (x != "\\L")
                        changed |= follow[p.rhs[i].name].insert(x).second;
                    if (fb.count("\\L"))
                        for (const auto& x : follow[nt])
                            changed |= follow[p.rhs[i].name].insert(x).second;
                }
    }
    ParsingTable t;
    t.nonTerminals = g.nonTerminalsOrder;
    for (const auto& a : g.terminals) t.terminals.push_back(a);
    t.terminals.push_back("$");
    for (const auto& nt : g.nonTerminalsOrder)
        for (const auto& p : g.productions.at(nt))
            for (const auto& a : firstOfSeq(p.rhs)) {
                set<string> cols = (a == "\\L") ? follow[nt] : set<string>{a};
                for (const auto& c : cols) {
                    auto& cell = t.cells[nt][c];
                    if (cell.isProduction() && !(cell.production == p)) {
                        t.isLL1 = false;
                        t.conflicts.push_back("Conflict at [" + nt + ", " + c + "]");
                    } else cell = TableEntry::productionEntry(p);
                }
            }
    for (const auto& nt : g.nonTerminalsOrder)
        for (const auto& b : follow[nt])
            if (t.cells[nt][b].isEmpty()) t.cells[nt][b] = TableEntry::synchEntry();
    return t;
}