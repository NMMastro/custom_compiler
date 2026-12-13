// object.h - the in-memory object file shared by the assembler and linker.
//
// An ObjectFile is machine code plus everything a linker or loader needs to
// place that code somewhere other than address 0:
//
//   relocations  offsets of 8-byte words that hold an absolute address into
//                this file (written by ".8byte label"); the loader adds the
//                load address to each
//   imports      each *use* of a symbol defined in another file: the offset of
//                the placeholder word and the symbol's name (".import name")
//   exports      symbols this file makes visible to others (".export name")
//
// All offsets are relative to the start of `code`. The ARMCOM container
// (armcom.h) is the serialized form of this struct; the linker merges several
// of them into one.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace arm64 {

// A named symbol at a position in the code.
struct SymbolRef {
    std::string name;
    uint64_t offset;  // for imports: where the address is needed; for exports: the label's address
};

// Machine code plus what a linker needs to move and connect it (see above).
struct ObjectFile {
    std::vector<uint8_t> code;
    std::vector<uint64_t> relocations;
    std::vector<SymbolRef> imports;
    std::vector<SymbolRef> exports;
};

}  // namespace arm64
