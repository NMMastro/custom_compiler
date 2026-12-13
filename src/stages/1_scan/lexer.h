// lexer.h - the NCCL scanner.
//
// Turns NCCL source text into the token kinds named in the NCCL specification
// (ID, NUM, LPAREN, ..., and the keywords WAIN, LONG, IF, ...) using Simplified
// Maximal Munch over the DFA in nccl_dfa.h, then:
//
//   * skips whitespace and "//" comments between tokens,
//   * reports an ID that spells a reserved word as that keyword,
//   * rejects a NUM whose value does not fit in a signed 64-bit integer.
//
// Output matches the reference scanner, so it can feed either our parser
// or the reference one.
#pragma once

#include <string_view>
#include <vector>

#include "shared/token.h"

namespace nccl {

// Stage 1: tokenizes a whole NCCL program. Throws CompileError (stage
// "scanner") on lexically invalid input.
std::vector<common::Token> scan(std::string_view source);

}  // namespace nccl
