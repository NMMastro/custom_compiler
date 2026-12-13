// token.cc - reading and writing the "KIND lexeme" token format (see token.h).
#include "shared/token.h"

#include <istream>
#include <ostream>
#include <sstream>

namespace common {

// One token per non-blank line: the first field is the kind, the second (if
// any) the lexeme.
std::vector<Token> readTokens(std::istream& in) {
    std::vector<Token> tokens;
    std::string line;

    while (std::getline(in, line)) {
        std::istringstream fields(line);
        Token token;
        if (!(fields >> token.kind)) continue;
        fields >> token.lexeme;                 // may legitimately be absent (ex: NEWLINE)
        tokens.push_back(std::move(token));
    }
    return tokens;
}

// Tokens with an empty lexeme (NEWLINE) print as just their kind.
void writeTokens(std::ostream& out, const std::vector<Token>& tokens) {
    for (const Token& token : tokens) {
        out << token.kind;
        if (!token.lexeme.empty()) out << ' ' << token.lexeme;
        out << '\n';
    }
}

}  // namespace common
