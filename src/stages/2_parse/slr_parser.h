// slr_parser.h - a table-driven SLR(1) bottom-up parser.
//
// The parser is generic over a grammar and its automaton, given in the
// component format (see grammar.h). Parsing keeps a stack of
// automaton states alongside a stack of partially built subtrees:
//
//   loop:
//     state = top of state stack; next = kind of the next input token
//     if REDUCTIONS[state, next] = rule r:
//         pop |rhs(r)| states and subtrees; make them children of a new
//         node for r; push TRANSITIONS[new top, lhs(r)] and the node
//     else if TRANSITIONS[state, next] = s:
//         shift: push s and a leaf for the token
//     else: syntax error
//   until the accepting state is reached
//
// Input is wrapped in BOF ... EOF to match the augmented grammar. A syntax
// error throws CompileError with the message "syntax error at token k", where
// k is one more than the number of source tokens successfully shifted (BOF and
// EOF do not count) - the same position the reference parser reports.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "shared/parse_tree.h"
#include "shared/token.h"

namespace nccl {

// One grammar production, "lhs → rhs".
struct Rule {
    std::string lhs;
    std::vector<std::string> rhs;  // empty for ε
};

// A grammar plus its SLR(1) automaton, ready to drive parse().
struct ParseTables {
    std::vector<Rule> rules;
    std::map<std::pair<int, std::string>, int> transitions;  // (state, symbol) → state
    std::map<std::pair<int, std::string>, int> reductions;   // (state, lookahead) → rule
    int acceptState = -1;

    // Parses .CFG, .TRANSITIONS and .REDUCTIONS components (in that order).
    static ParseTables parse(std::string_view cfg, std::string_view transitions, std::string_view reductions);
};

// The NCCL tables from grammar.h, built once.
const ParseTables& ncclTables();

// Parses a token sequence. Returns the tree rooted at the grammar's original
// start symbol (the augmented "start BOF ... EOF" wrapper is removed).
std::unique_ptr<common::Node> parse(const std::vector<common::Token>& tokens, const ParseTables& tables);

// Convenience: parse NCCL tokens with the NCCL tables.
std::unique_ptr<common::Node> parse(const std::vector<common::Token>& tokens);

}  // namespace nccl
