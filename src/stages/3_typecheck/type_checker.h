// type_checker.h - context-sensitive analysis for NCCL.
//
// Checks everything the grammar cannot express and annotates the tree with
// types, following the "Context-Sensitive Syntax" section of the NCCL
// specification:
//
//   names        each procedure has its own symbol table; a variable must be
//                declared (once) in the procedure that uses it; a procedure
//                must be declared before it is called and may not share a
//                name with a variable in the calling procedure
//   signatures   a call's argument count and types must match the callee's
//                parameter list exactly
//   types        every expr / term / factor / lvalue, and every NUM, NULL and
//                variable ID, gets a type: "long" or "long*". Pointer
//                arithmetic is limited to ptr+int, int+ptr, ptr-int, ptr-ptr.
//   statements   assignment sides agree; tests compare like types; println,
//                putchar take long; delete takes long*; wain's second
//                parameter and every return expression are long
//
// Each violation throws CompileError (stage "type checker") naming the rule
// that failed. On success every expression node carries its type, and the
// tree can be printed as a .typed file (nccl compile --emit=typed).
#pragma once

#include "shared/parse_tree.h"

namespace nccl {

// Stage 3: checks `root` (a "procedures" tree from the parser) and annotates
// it with types in place.
void typeCheck(common::Node& root);

}  // namespace nccl
