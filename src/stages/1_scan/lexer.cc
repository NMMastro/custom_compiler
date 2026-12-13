// lexer.cc - stage 1: NCCL source text → tokens.
//
// See lexer.h for what the scanner accepts and rejects.
#include "stages/1_scan/lexer.h"

#include <map>
#include <string>

#include "shared/dfa.h"
#include "shared/error.h"
#include "stages/1_scan/nccl_dfa.h"

namespace nccl {

namespace {

// Reserved words and the token kind each one becomes.
const std::map<std::string, std::string> kKeywords = {
    {"wain", "WAIN"},       {"long", "LONG"},     {"if", "IF"},           {"else", "ELSE"},
    {"while", "WHILE"},     {"println", "PRINTLN"}, {"putchar", "PUTCHAR"}, {"getchar", "GETCHAR"},
    {"return", "RETURN"},   {"NULL", "NULL"},     {"new", "NEW"},         {"delete", "DELETE"},
};

// The whitespace characters that may separate tokens.
bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// Classifies a lexeme the DFA accepted in `state`.
std::string kindFor(const std::string& state, const std::string& text) {
    if (state == "zero") return "NUM";

    if (state == "ID") {
        auto keyword = kKeywords.find(text);
        if (keyword != kKeywords.end()) return keyword->second;
    }
    return state;
}

// Throws if a NUM's digits do not fit in a signed 64-bit integer.
void checkNumRange(const std::string& text) {
    try {
        std::stoll(text);
    } catch (const std::out_of_range&) {
        throw common::CompileError("scanner", "numeric literal " + text + " does not fit in 64 bits");
    }
}

}  // namespace

// Skips whitespace and comments, and munches everything else into tokens.
std::vector<common::Token> scan(std::string_view source) {
    static const common::Dfa dfa = common::Dfa::parse(kNcclDfa);

    std::vector<common::Token> tokens;
    size_t pos = 0;

    while (pos < source.size()) {
        if (isSpace(source[pos])) {
            ++pos;
        } else if (source.substr(pos, 2) == "//") {
            while (pos < source.size() && source[pos] != '\n') ++pos;
        } else {
            common::Dfa::Lexeme lexeme = dfa.munch(source, pos);
            std::string kind = kindFor(lexeme.state, lexeme.text);
            if (kind == "NUM") checkNumRange(lexeme.text);
            tokens.push_back({std::move(kind), std::move(lexeme.text)});
        }
    }
    return tokens;
}

}  // namespace nccl
