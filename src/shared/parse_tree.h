// parse_tree.h - the parse tree passed between the NCCL compiler's stages.
//
// A Node is either
//
//   * an internal node for a grammar rule: `symbol` is the left-hand side and
//     `rhs` the right-hand side, with one child per rhs symbol, or
//   * a leaf for a token: `symbol` is the token kind and `lexeme` its text.
//
// The type checker fills in `type` ("long" or "long*") on expression nodes;
// everywhere else it stays empty.
//
// Text formats (.tree and .typed):
//
//   procedures main                 rule node: "lhs rhs..." (".EMPTY" for ε)
//   main LONG WAIN LPAREN ...
//   LONG long                       leaf: "KIND lexeme"
//   ...
//   expr term : long                .typed adds " : type" to typed nodes
//
// A file is a preorder traversal: each rule line is followed, recursively, by
// the subtrees of its rhs symbols in order. Symbols starting with a lowercase
// letter are nonterminals; everything else (token kinds, BOF, EOF) is a leaf.
#pragma once

#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

namespace common {

struct Node {
    std::string symbol;                          // lhs nonterminal, or token kind
    std::vector<std::string> rhs;                // rule nodes only
    std::string lexeme;                          // leaf nodes only
    std::string type;                            // "", "long", or "long*"
    std::vector<std::unique_ptr<Node>> children; // one per rhs symbol

    // True for a token, false for a rule (even an ε rule with no children).
    bool isLeaf() const;

    // The rule as written in the grammar, e.g. "expr expr PLUS term" or
    // "dcls .EMPTY"; for a leaf, "KIND lexeme". This is what the stages match on.
    std::string rule() const;

    // The i-th child (0-based), by rhs position.
    const Node& child(size_t i) const { return *children.at(i); }
    Node& child(size_t i) { return *children.at(i); }
};

// True for grammar nonterminals (lowercase first letter).
bool isNonterminal(const std::string& symbol);

// Reads a .tree or .typed file. Accepts either the "procedures" root the
// reference tools emit or the fully augmented "start BOF procedures EOF" form;
// in the latter case the "procedures" subtree is returned.
std::unique_ptr<Node> readTree(std::istream& in);

// Writes the tree in preorder; with `withTypes`, typed nodes get " : type".
void writeTree(std::ostream& out, const Node& root, bool withTypes);

}  // namespace common
