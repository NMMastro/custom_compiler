// token.h - the Token type and the one-token-per-line text format.
//
// Both scanners in the toolchain (NCCL source and ARM64 assembly) produce a
// sequence of Tokens, and both consumers (the NCCL parser and the assembler)
// accept one. The text format is the same everywhere: "KIND lexeme".
#pragma once

#include <iosfwd>
#include <string>
#include <vector>

namespace common {

struct Token {
    std::string kind;    // e.g. "ID", "NUM", "LPAREN", "REG", "NEWLINE"
    std::string lexeme;  // the exact source text; empty for NEWLINE

    bool operator==(const Token&) const = default;
};

// Reads "KIND lexeme" lines until end of stream. Blank lines are skipped.
std::vector<Token> readTokens(std::istream& in);

// Writes tokens in the "KIND lexeme" format, one per line.
void writeTokens(std::ostream& out, const std::vector<Token>& tokens);

}  // namespace common
