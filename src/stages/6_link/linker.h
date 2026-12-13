// linker.h - combines object files into one.
//
// Each input's code is placed after the previous one's, so the i-th file is
// shifted by offset_i = total size of files 0..i-1. Then:
//
//   relocations  every relocated word in file i has offset_i added to it
//                (it held an address relative to that file's own start) and is
//                kept as a relocation in the output, now relative to the
//                merged file
//   exports      shifted by offset_i; two files exporting the same name is an
//                error
//   imports      each use whose name matches an export is patched with the
//                exported address and becomes a relocation; uses that match
//                nothing stay imports, so the output can be linked again
//
// The result is an ObjectFile like any other: link() is associative, and a
// fully linked program (no imports left) can be stripped to raw machine code
// and run at address 0, or handed to a loader with its relocations intact.
#pragma once

#include <vector>

#include "shared/object.h"

namespace arm64 {

// Links the objects in order. Throws CompileError on duplicate exports.
ObjectFile link(const std::vector<ObjectFile>& objects);

// Throws CompileError if the object still imports any symbol. Call before
// stripping to raw code, since unresolved imports would run as address 0.
void requireFullyLinked(const ObjectFile& object);

}  // namespace arm64
