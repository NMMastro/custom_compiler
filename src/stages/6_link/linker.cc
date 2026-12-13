// linker.cc - stage 6: merges object files into one program.
//
// See linker.h for how relocations, exports and imports are combined.
#include "stages/6_link/linker.h"

#include <map>
#include <set>
#include <string>

#include "shared/error.h"

namespace arm64 {

namespace {

using common::CompileError;

// The 8-byte little-endian word at `offset` in `code`.
uint64_t readWord(const std::vector<uint8_t>& code, uint64_t offset) {
    if (offset + 8 > code.size()) throw CompileError("linker", "footer entry points outside the code");

    uint64_t value = 0;
    for (int i = 0; i < 8; ++i) value |= static_cast<uint64_t>(code[offset + i]) << (8 * i);
    return value;
}

// Overwrites the 8-byte word at `offset` in `code`.
void writeWord(std::vector<uint8_t>& code, uint64_t offset, uint64_t value) {
    if (offset + 8 > code.size()) throw CompileError("linker", "footer entry points outside the code");

    for (int i = 0; i < 8; ++i) code[offset + i] = static_cast<uint8_t>(value >> (8 * i));
}

}  // namespace

// Two passes: place every file's code and collect the exports, then patch
// each import with the export it names.
ObjectFile link(const std::vector<ObjectFile>& objects) {
    ObjectFile out;

    // Pass 1: concatenate code, shift relocations and exports, and collect the
    // merged export table. Imports are deferred until every export is known.
    std::map<std::string, uint64_t> exportTable;
    std::vector<SymbolRef> pendingImports;

    for (const ObjectFile& object : objects) {
        uint64_t offset = out.code.size();
        out.code.insert(out.code.end(), object.code.begin(), object.code.end());

        for (uint64_t rel : object.relocations) {
            writeWord(out.code, offset + rel, readWord(out.code, offset + rel) + offset);
            out.relocations.push_back(offset + rel);
        }
        for (const SymbolRef& exp : object.exports) {
            if (exportTable.count(exp.name)) throw CompileError("linker", "duplicate symbol '" + exp.name + "'");
            exportTable[exp.name] = offset + exp.offset;
            out.exports.push_back({exp.name, offset + exp.offset});
        }
        for (const SymbolRef& imp : object.imports) pendingImports.push_back({imp.name, offset + imp.offset});
    }

    // Pass 2: resolve imports against the merged exports.
    for (const SymbolRef& imp : pendingImports) {
        auto found = exportTable.find(imp.name);
        if (found == exportTable.end()) {
            out.imports.push_back(imp);
        } else {
            writeWord(out.code, imp.offset, found->second);
            out.relocations.push_back(imp.offset);
        }
    }
    return out;
}

// Lists every missing name once, in alphabetical order.
void requireFullyLinked(const ObjectFile& object) {
    std::set<std::string> missing;
    for (const SymbolRef& imp : object.imports) missing.insert(imp.name);
    if (missing.empty()) return;

    std::string names;
    for (const std::string& name : missing) names += (names.empty() ? "" : ", ") + name;
    throw CompileError("linker", "undefined symbol(s): " + names);
}

}  // namespace arm64
