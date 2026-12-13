// assembler.h - two-pass ARM64 assembler producing an ObjectFile.
//
// Source lines have the shape
//
//     [label: ...] [instruction | directive]      // comment
//
// Any number of labels may precede the instruction; a label on its own line
// names the next thing emitted. Directives:
//
//     .8byte value      emit one 8-byte word; value is an integer or a label
//     .import name      `name` is defined in another object file
//     .export name      make the label `name` visible to other object files
//
// Pass 1 measures each line (4 bytes per instruction, 8 per .8byte) to assign
// every label an address. Pass 2 encodes. Label references are resolved as:
//
//     b / b.cond / ldr   PC-relative: label − address of this instruction
//     .8byte             absolute, plus a relocation entry so a loader can fix
//                        it up; an imported name emits 0 plus an import entry
//
// Errors (unknown mnemonic, bad operand, duplicate or undefined label,
// immediate out of range, ...) throw CompileError with an "ERROR: "-prefixable
// message, as the reference assembler does.
#pragma once

#include <iosfwd>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "shared/object.h"
#include "shared/token.h"

namespace arm64 {

// Label name → address, in definition order (for printing a symbol table).
using SymbolTable = std::vector<std::pair<std::string, uint64_t>>;

// Assembles a token stream (as produced by tokenizeAssembly). If `symbols` is
// given, it receives the label table.
ObjectFile assemble(const std::vector<common::Token>& tokens, SymbolTable* symbols = nullptr);

// Convenience: tokenize and assemble source text.
ObjectFile assemble(std::string_view source, SymbolTable* symbols = nullptr);

}  // namespace arm64
