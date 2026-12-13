// parse_tree.cc - see parse_tree.h.
#include "common/parse_tree.h"

#include <istream>
#include <ostream>
#include <sstream>

#include "common/error.h"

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

bool Node::isLeaf() const { return !isNonterminal(symbol); }

std::string Node::rule() const {
    if (isLeaf()) return symbol + " " + lexeme;
    std::string text = symbol;
    if (rhs.empty()) return text + " .EMPTY";
    for (const std::string& s : rhs) text += " " + s;
    return text;
}

bool isNonterminal(const std::string& symbol) {
    return !symbol.empty() && symbol[0] >= 'a' && symbol[0] <= 'z';
}

std::unique_ptr<Node> readTree(std::istream& in) {
    std::unique_ptr<Node> root = readNode(in);
    if (root->symbol == "start" && root->children.size() == 3) return std::move(root->children[1]);
    return root;
}

void writeTree(std::ostream& out, const Node& node, bool withTypes) {
    out << node.rule();
    if (withTypes && !node.type.empty()) out << " : " << node.type;
    out << '\n';
    for (const auto& child : node.children) writeTree(out, *child, withTypes);
}

}  // namespace common
