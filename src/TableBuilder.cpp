#include "../include/TableBuilder.h"
#include <fstream>

// Puts prod into M[A, t]; a different production already there is an LL(1) conflict
static void placeProduction(ParsingTable& table, const Production& prod, const string& t) {
    TableEntry& cell = table.cells[prod.lhs][t];
    if (cell.isProduction()) {
        if (cell.production == prod) return; // same rule reached twice (FIRST and FOLLOW)
        table.isLL1 = false;
        table.conflicts.push_back("Conflict at M[" + prod.lhs + ", " + t + "]: "
                                  + cell.production.toString() + "  vs  " + prod.toString());
        return; // keep the first production so the table stays usable
    }
    cell = TableEntry::productionEntry(prod);
}

ParsingTable TableBuilder::build(const Grammar& grammar, const FirstFollow& sets) {
    ParsingTable table;
    table.nonTerminals = grammar.nonTerminalsOrder;
    table.terminals.assign(grammar.terminals.begin(), grammar.terminals.end());
    table.terminals.push_back(FirstFollow::END); // "\L" is never a column

    for (const auto& nt : grammar.nonTerminalsOrder) {
        for (const auto& prod : grammar.productions.at(nt)) {
            set<string> firstAlpha = sets.firstOfSequence(prod.rhs);
            for (const auto& a : firstAlpha) {
                if (a != FirstFollow::LAMBDA) placeProduction(table, prod, a);
            }
            // alpha can derive lambda: use A -> alpha on everything in FOLLOW(A)
            if (firstAlpha.count(FirstFollow::LAMBDA)) {
                for (const auto& b : sets.follow(nt)) placeProduction(table, prod, b);
            }
        }
    }

    // SYNCH only fills cells that are still empty, never a production
    for (const auto& nt : grammar.nonTerminalsOrder) {
        for (const auto& b : sets.follow(nt)) {
            TableEntry& cell = table.cells[nt][b];
            if (cell.isEmpty()) cell = TableEntry::synchEntry();
        }
    }
    return table;
}

void TableBuilder::writeText(const ParsingTable& table, ostream& out) {
    out << "Predictive Parsing Table (empty cells = error)" << endl;
    for (const auto& nt : table.nonTerminals) {
        out << endl << nt << ":" << endl;
        for (const auto& t : table.terminals) {
            const TableEntry& cell = table.get(nt, t);
            if (!cell.isEmpty()) {
                out << "  M[" << nt << ", " << t << "] = " << cell.toString() << endl;
            }
        }
    }
    out << endl;
    if (table.isLL1) {
        out << "Grammar is LL(1): no conflicts." << endl;
    } else {
        out << "Grammar is NOT LL(1): " << table.conflicts.size() << " conflict(s)" << endl;
        for (const auto& c : table.conflicts) out << "  " << c << endl;
    }
}

// Quotes a CSV field and doubles any quote inside it
static string csvField(const string& s) {
    string result = "\"";
    for (char c : s) {
        if (c == '"') result += '"';
        result += c;
    }
    return result + "\"";
}

void TableBuilder::writeCsv(const ParsingTable& table, ostream& out) {
    out << csvField("NonTerminal");
    for (const auto& t : table.terminals) out << "," << csvField(t);
    out << endl;
    for (const auto& nt : table.nonTerminals) {
        out << csvField(nt);
        for (const auto& t : table.terminals) out << "," << csvField(table.get(nt, t).toString());
        out << endl;
    }
}

bool TableBuilder::exportFiles(const ParsingTable& table, const string& basePath) {
    ofstream txt(basePath + ".txt");
    ofstream csv(basePath + ".csv");
    if (!txt || !csv) return false;
    writeText(table, txt);
    writeCsv(table, csv);
    return true;
}
