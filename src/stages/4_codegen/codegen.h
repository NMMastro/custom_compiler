// codegen.h - ARM64 code generation for NCCL.
//
// Translates a type-annotated parse tree into ARM64 assembly text that runs
// on the emulator once linked with the runtime libraries (print,
// init/new/delete). The output is deliberately simple and regular:
//
//   * Every expression leaves its value in x0. Binary operators evaluate the
//     left operand, push it, evaluate the right operand, pop the left into x1,
//     and combine. No register allocation is attempted.
//   * Each procedure gets a stack frame addressed through x29; parameters
//     live above it, locals below it (see CODEGEN.md for the layout).
//   * wain is emitted first so that execution starts at address 0, and its
//     prologue loads the constants every other procedure relies on:
//
//       x6   NULL (−65536)        x10  address of print
//       x8   8 (word size)        x11  stdin address   x12  stdout address
//
//   * Labels: procedures are "F<name>" (so user names cannot collide with the
//     runtime's labels), control flow uses numbered labels ("else1", ...).
//
// The generated assembly is annotated with "//" comments naming the source
// construct each block implements, so the output is readable on its own.
#pragma once

#include <string>

#include "shared/parse_tree.h"

namespace nccl {

// Stage 4: generates assembly for a type-checked "procedures" tree.
std::string generate(const common::Node& root);

}  // namespace nccl
