#include "../include/GrammarTransform.h"
#include <algorithm>
#include <fstream>

using namespace std;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

vector<Symbol> GrammarTransform::concatRhs(const vector<Symbol>& a, const vector<Symbol>& b) {
    vector<Symbol> result;
    for (const auto& s : a) {
        if (!s.isLambda()) result.push_back(s);
    }
    for (const auto& s : b) {
        if (!s.isLambda()) result.push_back(s);
    }
    if (result.empty()) {
        result.push_back(Symbol::lambda());
    }
    return result;
}

bool GrammarTransform::containsRhs(const vector<Production>& prods, const vector<Symbol>& rhs) {
    for (const auto& p : prods) {
        if (p.rhs == rhs) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Step 1: Indirect & Direct Left Recursion Elimination (Algorithm 4.19)
// ---------------------------------------------------------------------------

bool GrammarTransform::eliminateDirectLeftRecursion(Grammar& grammar, const string& nt) {
    const vector<Production>& existing = grammar.productions[nt];

    vector<vector<Symbol>> alphas; // A -> A alpha
    vector<vector<Symbol>> betas;  // A -> beta (does not start with A)
    bool hasSelfLoop = false;

    for (const auto& prod : existing) {
        if (!prod.isLambda() && prod.rhs[0].isNonTerminal() && prod.rhs[0].name == nt) {
            vector<Symbol> alpha(prod.rhs.begin() + 1, prod.rhs.end());
            if (alpha.empty()) {
                // Degenerate unit self-loop A -> A: drop it safely
                hasSelfLoop = true;
            } else {
                alphas.push_back(alpha);
            }
        } else {
            betas.push_back(prod.rhs);
        }
    }

    if (alphas.empty()) {
        if (hasSelfLoop) {
            vector<Production> cleaned;
            for (const auto& b : betas) {
                if (!containsRhs(cleaned, b)) cleaned.emplace_back(nt, b);
            }
            grammar.productions[nt] = cleaned;
            return true;
        }
        return false;
    }

    string primeNt = grammar.makeFreshNonTerminal(nt);
    grammar.addNonTerminal(primeNt);
    Symbol primeSym = Symbol::nonTerminal(primeNt);

    // A -> beta_1 A' | beta_2 A' | ...
    vector<Production> newAProds;
    if (betas.empty()) {
        newAProds.emplace_back(nt, vector<Symbol>{primeSym});
    } else {
        for (const auto& beta : betas) {
            vector<Symbol> rhs = concatRhs(beta, {primeSym});
            if (!containsRhs(newAProds, rhs)) {
                newAProds.emplace_back(nt, rhs);
            }
        }
    }

    // A' -> alpha_1 A' | alpha_2 A' | ... | \L
    vector<Production> newPrimeProds;
    for (const auto& alpha : alphas) {
        vector<Symbol> rhs = concatRhs(alpha, {primeSym});
        if (!containsRhs(newPrimeProds, rhs)) {
            newPrimeProds.emplace_back(primeNt, rhs);
        }
    }
    newPrimeProds.emplace_back(primeNt, vector<Symbol>{Symbol::lambda()});

    grammar.productions[nt] = newAProds;
    grammar.productions[primeNt] = newPrimeProds;
    return true;
}

bool GrammarTransform::eliminateLeftRecursion(Grammar& grammar) {
    bool modified = false;

    // Snapshot original nonterminal order (startSymbol is index 0)
    vector<string> order = grammar.nonTerminalsOrder;

    for (size_t i = 0; i < order.size(); ++i) {
        const string& Ai = order[i];

        // Substitute A_j -> delta into every production A_i -> A_j gamma (for j < i)
        for (size_t j = 0; j < i; ++j) {
            const string& Aj = order[j];
            const vector<Production>& ajProds = grammar.productions[Aj];
            vector<Production> updated;
            bool substituted = false;

            for (const auto& prod : grammar.productions[Ai]) {
                if (!prod.isLambda() && prod.rhs[0].isNonTerminal() && prod.rhs[0].name == Aj) {
                    vector<Symbol> gamma(prod.rhs.begin() + 1, prod.rhs.end());
                    for (const auto& ajProd : ajProds) {
                        vector<Symbol> expanded = concatRhs(ajProd.rhs, gamma);
                        if (!containsRhs(updated, expanded)) {
                            updated.emplace_back(Ai, expanded);
                        }
                    }
                    substituted = true;
                } else {
                    if (!containsRhs(updated, prod.rhs)) {
                        updated.push_back(prod);
                    }
                }
            }

            if (substituted) {
                grammar.productions[Ai] = updated;
                modified = true;
            }
        }

        // Eliminate immediate left recursion among A_i's productions
        if (eliminateDirectLeftRecursion(grammar, Ai)) {
            modified = true;
        }
    }

    return modified;
}

// ---------------------------------------------------------------------------
// Step 2: Iterative Left Factoring (Algorithm 4.21)
// ---------------------------------------------------------------------------

bool GrammarTransform::leftFactorOnce(Grammar& grammar, const string& nt) {
    const vector<Production>& prods = grammar.productions[nt];
    if (prods.size() < 2) return false;

    // Find the longest non-empty common prefix shared by at least 2 productions
    size_t bestLen = 0;
    vector<Symbol> bestPrefix;

    for (size_t i = 0; i < prods.size(); ++i) {
        if (prods[i].isLambda()) continue;
        for (size_t j = i + 1; j < prods.size(); ++j) {
            if (prods[j].isLambda()) continue;

            size_t len = 0;
            size_t maxLen = min(prods[i].rhs.size(), prods[j].rhs.size());
            while (len < maxLen && prods[i].rhs[len] == prods[j].rhs[len]) {
                ++len;
            }
            if (len > bestLen) {
                bestLen = len;
                bestPrefix.assign(prods[i].rhs.begin(), prods[i].rhs.begin() + len);
            }
        }
    }

    if (bestLen == 0) return false;

    string primeNt = grammar.makeFreshNonTerminal(nt);
    grammar.addNonTerminal(primeNt);
    Symbol primeSym = Symbol::nonTerminal(primeNt);

    vector<Production> newAProds;
    vector<Production> newPrimeProds;
    bool insertedFactored = false;

    vector<Symbol> factoredRhs = concatRhs(bestPrefix, {primeSym});

    for (const auto& prod : prods) {
        bool matches = !prod.isLambda() && prod.rhs.size() >= bestLen;
        if (matches) {
            for (size_t k = 0; k < bestLen; ++k) {
                if (prod.rhs[k] != bestPrefix[k]) {
                    matches = false;
                    break;
                }
            }
        }

        if (matches) {
            if (!insertedFactored) {
                newAProds.emplace_back(nt, factoredRhs);
                insertedFactored = true;
            }
            vector<Symbol> remainder(prod.rhs.begin() + bestLen, prod.rhs.end());
            if (remainder.empty()) {
                remainder.push_back(Symbol::lambda());
            }
            if (!containsRhs(newPrimeProds, remainder)) {
                newPrimeProds.emplace_back(primeNt, remainder);
            }
        } else {
            if (!containsRhs(newAProds, prod.rhs)) {
                newAProds.push_back(prod);
            }
        }
    }

    grammar.productions[nt] = newAProds;
    grammar.productions[primeNt] = newPrimeProds;
    return true;
}

bool GrammarTransform::leftFactor(Grammar& grammar) {
    bool modified = false;
    bool changed = true;

    while (changed) {
        changed = false;
        // Iterate over snapshot because leftFactorOnce appends new _PRIME nonterminals
        vector<string> currentOrder = grammar.nonTerminalsOrder;
        for (const string& nt : currentOrder) {
            if (leftFactorOnce(grammar, nt)) {
                changed = true;
                modified = true;
                break; // restart cleanly on updated grammar
            }
        }
    }

    return modified;
}

// ---------------------------------------------------------------------------
// Combined Pipeline & Serialization
// ---------------------------------------------------------------------------

bool GrammarTransform::transform(Grammar& grammar) {
    bool lrChanged = eliminateLeftRecursion(grammar);
    bool lfChanged = leftFactor(grammar);
    return lrChanged || lfChanged;
}

void GrammarTransform::writeGrammar(const Grammar& grammar, ostream& out) {
    for (const string& nt : grammar.nonTerminalsOrder) {
        auto it = grammar.productions.find(nt);
        if (it == grammar.productions.end() || it->second.empty()) continue;

        out << "# " << nt << " = ";
        const auto& prods = it->second;
        for (size_t i = 0; i < prods.size(); ++i) {
            if (i > 0) out << " | ";
            if (prods[i].isLambda()) {
                out << "\\L";
            } else {
                for (size_t j = 0; j < prods[i].rhs.size(); ++j) {
                    if (j > 0) out << " ";
                    out << prods[i].rhs[j].toString();
                }
            }
        }
        out << "\n";
    }
}

bool GrammarTransform::saveGrammarFile(const Grammar& grammar, const string& path) {
    ofstream out(path);
    if (!out.is_open()) return false;
    writeGrammar(grammar, out);
    return true;
}
