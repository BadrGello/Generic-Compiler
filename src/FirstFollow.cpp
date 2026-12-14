#include "../include/FirstFollow.h"

const string FirstFollow::LAMBDA = "\\L";
const string FirstFollow::END = "$";

FirstFollow::FirstFollow(const Grammar& g) : grammar(g) {
    for (const auto& nt : grammar.nonTerminalsOrder) {
        firstSets[nt];
        followSets[nt];
    }
    computeFirst();
    computeFollow();
}

set<string> FirstFollow::firstOf(const Symbol& s) const {
    if (s.isLambda()) return {LAMBDA};
    if (s.isEndMarker()) return {END};
    if (s.isTerminal()) return {s.name};
    auto it = firstSets.find(s.name);
    return it == firstSets.end() ? set<string>() : it->second;
}

set<string> FirstFollow::firstOfSequence(const vector<Symbol>& seq) const {
    set<string> result;
    for (const auto& sym : seq) {
        set<string> f = firstOf(sym);
        bool nullable = f.erase(LAMBDA) > 0;
        result.insert(f.begin(), f.end());
        if (!nullable) return result; // Yi cannot vanish, later symbols are hidden
    }
    result.insert(LAMBDA); // every Yi was nullable (or the sequence is empty)
    return result;
}

const set<string>& FirstFollow::first(const string& nonTerminal) const {
    return firstSets.at(nonTerminal);
}

const set<string>& FirstFollow::follow(const string& nonTerminal) const {
    return followSets.at(nonTerminal);
}

void FirstFollow::computeFirst() {
    // Repeat until no FIRST set grows (handles nonterminals used before they are defined)
    bool changed;
    do {
        changed = false;
        for (const auto& nt : grammar.nonTerminalsOrder) {
            for (const auto& prod : grammar.productions.at(nt)) {
                set<string> f = firstOfSequence(prod.rhs);
                size_t before = firstSets[nt].size();
                firstSets[nt].insert(f.begin(), f.end());
                if (firstSets[nt].size() != before) changed = true;
            }
        }
    } while (changed);
}

void FirstFollow::computeFollow() {
    followSets[grammar.startSymbol].insert(END);

    bool changed;
    do {
        changed = false;
        for (const auto& nt : grammar.nonTerminalsOrder) {
            for (const auto& prod : grammar.productions.at(nt)) {
                const vector<Symbol>& rhs = prod.rhs;
                for (size_t i = 0; i < rhs.size(); ++i) {
                    if (!rhs[i].isNonTerminal()) continue;
                    set<string>& followB = followSets[rhs[i].name];
                    size_t before = followB.size();

                    // A -> alpha B beta: FIRST(beta) without lambda goes to FOLLOW(B)
                    vector<Symbol> beta(rhs.begin() + i + 1, rhs.end());
                    set<string> firstBeta = firstOfSequence(beta);
                    bool betaNullable = firstBeta.erase(LAMBDA) > 0;
                    followB.insert(firstBeta.begin(), firstBeta.end());

                    // beta can vanish: whatever follows A also follows B
                    if (betaNullable) {
                        const set<string>& followA = followSets[nt];
                        followB.insert(followA.begin(), followA.end());
                    }
                    if (followB.size() != before) changed = true;
                }
            }
        }
    } while (changed);
}

static void printSet(ostream& out, const set<string>& s) {
    out << "{ ";
    bool firstItem = true;
    for (const auto& x : s) {
        if (!firstItem) out << ", ";
        out << x;
        firstItem = false;
    }
    out << " }";
}

void FirstFollow::print(ostream& out) const {
    out << "FIRST sets:" << endl;
    for (const auto& nt : grammar.nonTerminalsOrder) {
        out << "  FIRST(" << nt << ") = ";
        printSet(out, firstSets.at(nt));
        out << endl;
    }
    out << "FOLLOW sets:" << endl;
    for (const auto& nt : grammar.nonTerminalsOrder) {
        out << "  FOLLOW(" << nt << ") = ";
        printSet(out, followSets.at(nt));
        out << endl;
    }
}
