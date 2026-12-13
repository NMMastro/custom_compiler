// slr_parser.cc - stage 2: tokens → parse tree, by SLR(1) shift-reduce parsing.
//
// See slr_parser.h for the algorithm, and grammar.h for the tables it runs on.
#include "stages/2_parse/slr_parser.h"

#include <deque>
#include <sstream>

#include "shared/error.h"
#include "stages/2_parse/grammar.h"

namespace nccl {

namespace {

using common::CompileError;
using common::Node;
using common::Token;

// Reads the lines of a component, skipping its ".NAME" header line.
std::vector<std::string> componentLines(std::string_view text) {
    std::istringstream in{std::string(text)};
    std::vector<std::string> lines;
    std::string line;

    std::getline(in, line);  // header
    while (std::getline(in, line)) {
        if (!line.empty()) lines.push_back(line);
    }
    return lines;
}

}  // namespace

// Reads the three components into the rule list and the two lookup maps.
ParseTables ParseTables::parse(std::string_view cfg, std::string_view transitions, std::string_view reductions) {
    ParseTables tables;

    // .CFG: "lhs rhs..." per line; rule numbers are line positions.
    for (const std::string& line : componentLines(cfg)) {
        std::istringstream fields(line);
        Rule rule;
        fields >> rule.lhs;
        for (std::string s; fields >> s;) {
            if (s != ".EMPTY") rule.rhs.push_back(s);
        }
        tables.rules.push_back(std::move(rule));
    }

    // .TRANSITIONS: "from symbol to".
    for (const std::string& line : componentLines(transitions)) {
        std::istringstream fields(line);
        int from, to;
        std::string symbol;
        fields >> from >> symbol >> to;
        tables.transitions[{from, symbol}] = to;
    }

    // .REDUCTIONS: "state rule lookahead", or "state rule .ACCEPT".
    for (const std::string& line : componentLines(reductions)) {
        std::istringstream fields(line);
        int state, rule;
        std::string lookahead;
        fields >> state >> rule >> lookahead;
        if (lookahead == ".ACCEPT") {
            tables.acceptState = state;
        } else {
            tables.reductions[{state, lookahead}] = rule;
        }
    }

    if (tables.acceptState < 0) throw CompileError("parser", "parse tables have no accepting state");
    return tables;
}

// Built on first use and kept for the life of the program.
const ParseTables& ncclTables() {
    static const ParseTables tables = ParseTables::parse(kNcclCfg, kNcclTransitions, kNcclReductions);
    return tables;
}

// The shift-reduce loop described in slr_parser.h. Reductions are tried before
// shifts, so a state with both resolves the conflict in favour of reducing.
std::unique_ptr<Node> parse(const std::vector<Token>& tokens, const ParseTables& tables) {
    // Input, wrapped for the augmented grammar.
    std::deque<Token> input;
    input.push_back({"BOF", "BOF"});
    input.insert(input.end(), tokens.begin(), tokens.end());
    input.push_back({"EOF", "EOF"});

    std::vector<int> states{0};
    std::vector<std::unique_ptr<Node>> forest;  // subtrees, parallel to states[1..]
    int shifted = 0;                            // source tokens consumed, for error positions

    auto syntaxError = [&]() {
        throw CompileError("parser", "syntax error at token " + std::to_string(shifted + 1));
    };

    while (true) {
        int state = states.back();
        if (state == tables.acceptState) break;
        if (input.empty()) syntaxError();
        const std::string& next = input.front().kind;

        if (auto reduce = tables.reductions.find({state, next}); reduce != tables.reductions.end()) {
            // Reduce: the top |rhs| subtrees become the children of a new node.
            const Rule& rule = tables.rules[static_cast<size_t>(reduce->second)];
            auto node = std::make_unique<Node>();
            node->symbol = rule.lhs;
            node->rhs = rule.rhs;

            size_t n = rule.rhs.size();
            node->children.assign(std::make_move_iterator(forest.end() - static_cast<std::ptrdiff_t>(n)),
                                  std::make_move_iterator(forest.end()));
            forest.resize(forest.size() - n);
            states.resize(states.size() - n);

            // Goto: follow the lhs edge from the state now on top.
            auto go = tables.transitions.find({states.back(), rule.lhs});
            if (go == tables.transitions.end()) throw CompileError("parser", "no goto for " + rule.lhs);
            states.push_back(go->second);
            forest.push_back(std::move(node));

        } else if (auto shift = tables.transitions.find({state, next}); shift != tables.transitions.end()) {
            // Shift: the next token becomes a leaf.
            auto leaf = std::make_unique<Node>();
            leaf->symbol = input.front().kind;
            leaf->lexeme = input.front().lexeme;
            if (next != "BOF" && next != "EOF") ++shifted;

            input.pop_front();
            states.push_back(shift->second);
            forest.push_back(std::move(leaf));

        } else {
            syntaxError();
        }
    }

    // In the accepting state the forest holds the right-hand side of rule 0,
    // "BOF <original start> EOF"; the middle subtree is the result.
    if (forest.size() != 3) throw CompileError("parser", "malformed accept");
    return std::move(forest[1]);
}

// Stage 2 entry point: NCCL tokens with the NCCL tables.
std::unique_ptr<Node> parse(const std::vector<Token>& tokens) {
    return parse(tokens, ncclTables());
}

}  // namespace nccl
