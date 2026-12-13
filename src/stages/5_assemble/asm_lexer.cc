// asm_lexer.cc - assembly source text → tokens, for the assembler.
//
// See asm_lexer.h for the token kinds.
#include "stages/5_assemble/asm_lexer.h"

#include <map>

#include "shared/dfa.h"
#include "stages/5_assemble/asm_dfa.h"

namespace arm64 {

namespace {

// Maps the DFA's intermediate accepting states to token kinds. States not
// listed here (DOTID, ID, LABEL, HEXINT, INT, ...) are already named after
// their kind.
const std::map<std::string, std::string> kStateToKind = {
    {"zero", "INT"},
    {"xonly", "ID"},
    {"xn", "REG"},
    {"xnn", "REG"},
    {"xz", "ID"},
    {"xzr", "ZREG"},
};

// The token kind for a lexeme the DFA accepted in `state`.
std::string kindFor(const std::string& state) {
    auto it = kStateToKind.find(state);
    return it == kStateToKind.end() ? state : it->second;
}

}  // namespace

// Like the NCCL scanner, except that a newline is a token rather than
// whitespace.
std::vector<common::Token> tokenizeAssembly(std::string_view source) {
    static const common::Dfa dfa = common::Dfa::parse(kAsmDfa);

    std::vector<common::Token> tokens;
    size_t pos = 0;

    while (pos < source.size()) {
        char c = source[pos];
        if (c == '\n') {
            tokens.push_back({"NEWLINE", ""});
            ++pos;
        } else if (c == ' ' || c == '\t' || c == '\r') {
            ++pos;
        } else if (source.substr(pos, 2) == "//") {
            while (pos < source.size() && source[pos] != '\n') ++pos;
        } else {
            common::Dfa::Lexeme lexeme = dfa.munch(source, pos);
            tokens.push_back({kindFor(lexeme.state), std::move(lexeme.text)});
        }
    }
    return tokens;
}

}  // namespace arm64
