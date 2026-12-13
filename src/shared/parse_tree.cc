// parse_tree.cc - parse tree nodes and the .tree / .typed text formats.
//
// See parse_tree.h for the format.
#include "shared/parse_tree.h"

#include <istream>
#include <ostream>
#include <sstream>

#include "shared/error.h"

namespace common {

namespace {

// Splits off a trailing " : type" annotation, if present.
void splitType(std::string& line, std::string& type) {
    for (const char* suffix : {" : long*", " : long"}) {
        std::string s = suffix;
        if (line.size() >= s.size() && line.compare(line.size() - s.size(), s.size(), s) == 0) {
            type = s.substr(3);
            line.erase(line.size() - s.size());
            return;
        }
    }
}

// Reads one node and, recursively, the subtree under it. The file is in
// preorder, so a rule line is followed directly by its children's lines.
std::unique_ptr<Node> readNode(std::istream& in) {
    std::string line;
    if (!std::getline(in, line)) throw CompileError("parse tree", "unexpected end of input");

    auto node = std::make_unique<Node>();
    splitType(line, node->type);

    std::istringstream fields(line);
    fields >> node->symbol;
    if (node->symbol.empty()) throw CompileError("parse tree", "blank line where a node was expected");

    if (isNonterminal(node->symbol)) {
        std::string s;
        while (fields >> s) {
            if (s == ".EMPTY") continue;
            node->rhs.push_back(s);
        }
        for (size_t i = 0; i < node->rhs.size(); ++i) node->children.push_back(readNode(in));
    } else {
        fields >> node->lexeme;
    }
    return node;
}

}  // namespace

// Token kinds start with an uppercase letter, nonterminals with a lowercase one.
bool Node::isLeaf() const { return !isNonterminal(symbol); }

// "lhs rhs..." for a rule ("lhs .EMPTY" if the rule is ε), "KIND lexeme" for a leaf.
std::string Node::rule() const {
    if (isLeaf()) return symbol + " " + lexeme;

    std::string text = symbol;
    if (rhs.empty()) return text + " .EMPTY";
    for (const std::string& s : rhs) text += " " + s;
    return text;
}

// Only the first character matters: grammar nonterminals are all lowercase.
bool isNonterminal(const std::string& symbol) {
    return !symbol.empty() && symbol[0] >= 'a' && symbol[0] <= 'z';
}

// Reads the whole tree, unwrapping a "start BOF procedures EOF" root if present.
std::unique_ptr<Node> readTree(std::istream& in) {
    std::unique_ptr<Node> root = readNode(in);
    if (root->symbol == "start" && root->children.size() == 3) return std::move(root->children[1]);
    return root;
}

// One line per node, parent before children (the mirror image of readNode).
void writeTree(std::ostream& out, const Node& node, bool withTypes) {
    out << node.rule();
    if (withTypes && !node.type.empty()) out << " : " << node.type;
    out << '\n';

    for (const auto& child : node.children) writeTree(out, *child, withTypes);
}

}  // namespace common
