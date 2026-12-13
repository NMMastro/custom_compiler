// armcom.h - the ARMCOM object-file container.
//
// ARMCOM is the toolchain's linkable object format: an ObjectFile serialized as
//
//   offset  size  contents
//   0       4     cookie 0x14000005 - the instruction "b 20", so that a raw
//                 emulator jumping to byte 0 skips the header harmlessly
//   4       8     endModule: total length of the file in bytes
//   12      8     endCode:   offset where the code ends and the footer begins
//   20      ...   machine code
//   endCode ...   footer records, each a sequence of 8-byte little-endian words:
//                   0x01  addr                       REL: word at addr holds an address
//                   0x11  addr  len  c1 … c_len      ESR: symbol used at addr
//                   0x12  addr  len  c1 … c_len      ESD: symbol defined at addr
//                 (symbol names are stored one ASCII character per word)
//
// Every address in an ARMCOM file is a *file* offset: the footer's addr
// fields, and also the values of relocated words (a ".8byte label" stores
// label + 20). In other words the file describes itself as loaded at address
// 0 with its header in place - which is why the cookie is the instruction
// "b 20": jumping to byte 0 skips the header and runs the code with every
// label already correct. Stripping the container therefore means removing the
// header and relocating by -20.
//
// The ObjectFile struct uses code offsets everywhere, so this module converts
// on the way in and out (footer addresses and relocated word values alike).
#pragma once

#include <cstdint>
#include <vector>

#include "shared/object.h"

namespace arm64 {

constexpr uint64_t kArmcomHeaderSize = 20;       // cookie + endModule + endCode
constexpr uint32_t kArmcomCookie = 0x14000005;   // the instruction "b 20"

// Serializes an ObjectFile into ARMCOM bytes.
std::vector<uint8_t> toArmcom(const ObjectFile& object);

// Parses ARMCOM bytes. Throws CompileError if the header or footer is malformed.
ObjectFile fromArmcom(const std::vector<uint8_t>& bytes);

// True if the bytes begin with the ARMCOM cookie.
bool isArmcom(const std::vector<uint8_t>& bytes);

}  // namespace arm64
