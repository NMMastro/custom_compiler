// asm_lexer.h - tokenizer for ARM64 assembly source.
//
// Produces the token kinds the assembler consumes:
//
//   ID      mnemonic, label use, or "sp"      add, loop, sp
//   REG     general register                  x0 .. x30
//   ZREG    the zero register                 xzr
//   INT     decimal integer, may be negative  0, 42, -8
//   HEXINT  hexadecimal integer               0x1f
//   DOTID   directive or condition suffix     .8byte, .import, .eq
//   LABEL   label definition, colon included  loop:
//   COMMA   LBRACK   RBRACK                   ,  [  ]
//   NEWLINE end of a source line (no lexeme)
//
// Spaces and tabs separate tokens; "//" starts a comment that runs to the end
// of the line. NEWLINE tokens are significant because the assembler treats
// each source line as one instruction or directive.
#pragma once

#include <string_view>
#include <vector>

#include "common/token.h"

namespace arm64 {

// Tokenizes a whole assembly source using Simplified Maximal Munch.
// Throws CompileError on input that cannot be tokenized.
std::vector<common::Token> tokenizeAssembly(std::string_view source);

}  // namespace arm64
