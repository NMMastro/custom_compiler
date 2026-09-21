#include "common/token.h"

#include <istream>
#include <ostream>
#include <sstream>

namespace common {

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

void writeTokens(std::ostream& out, const std::vector<Token>& tokens) {
    for (const Token& token : tokens) {
        out << token.kind;
        if (!token.lexeme.empty()) out << ' ' << token.lexeme;
        out << '\n';
    }
}

}
