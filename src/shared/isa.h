// isa.h - the ARM64 instruction subset: one table, shared by encoder and decoder.
//
// The toolchain targets a small, regular subset of ARM64. Every instruction is a
// 32-bit halfword built from a few fields:
//
//   Form            31                                   0   assembly
//   Rrr    (add..)  [ opcode11 ][ m:5 ][ fn:6 ][ n:5 ][ d:5 ]  add xd, xn, xm
//   Cmp             [ opcode11 ][ m:5 ][ fn:6 ][ n:5 ][11111]  cmp xn, xm
//   RBranch         [ opcode11 ][11111][000000][ n:5 ][00000]  br xn / blr xn
//   Mem             [ opcode11 ][ imm9   ][ 00 ][ n:5 ][ d:5 ]  ldur xd, [xn, i]
//   PcLoad          [ 01011000 ][      imm19       ][ d:5 ]   ldr xd, i
//   Branch          [ 000101 ][           imm26            ]   b i
//   CondBranch      [ 01010100 ][      imm19       ][0][cond] b.cond i
//
// Register number 31 is special: in the d and n slots it means sp, in the m
// slot it means xzr (always zero). Immediates are signed two's complement; the
// PC-relative ones are stored in halfwords (bytes / 4) but written in bytes.
//
// The assembler calls encode(); the emulator calls decode(). Because both go
// through the same table, an encoding mistake surfaces in both places at once.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace arm64 {

// The register slot rules for the 31st register number.
constexpr uint32_t kRegSpecial = 31;  // sp in d/n slots, xzr in the m slot

// Which operand layout an instruction uses (see the diagram above).
enum class Form { Rrr, Cmp, RBranch, Mem, PcLoad, Branch, CondBranch };

// Static description of one mnemonic.
struct InstrSpec {
    std::string_view mnemonic;
    Form form;
    uint32_t fixed;  // the opcode bits, already positioned
    uint32_t mask;   // which bits of the halfword are opcode (for decoding)
};

// A decoded or to-be-encoded instruction. Unused fields are zero.
struct Instr {
    const InstrSpec* spec = nullptr;
    uint32_t d = 0, n = 0, m = 0;  // register numbers, 0..31
    int64_t imm = 0;               // in bytes for Mem/PcLoad/Branch/CondBranch
    uint32_t cond = 0;             // CondBranch only
};

// Looks up an instruction by mnemonic ("add", "ldur", ...). "b" covers both the
// unconditional branch and b.cond; the condition is a separate field.
const InstrSpec* findInstr(std::string_view mnemonic);

// Condition codes for b.cond, as written after the dot ("eq", "ne", ...).
// findCondition maps a name to its 4-bit code; conditionName goes the other way.
std::optional<uint32_t> findCondition(std::string_view name);
std::string_view conditionName(uint32_t code);

// Immediate ranges, in bytes, for range checking and documentation.
struct ImmRange { int64_t min, max, multiple; };

// The range of the immediate field in a given form ({0, 0, 1} if it has none).
ImmRange immRange(Form form);

// Packs an Instr into its 32-bit encoding. Throws CompileError on out-of-range
// immediates, misaligned PC-relative offsets, or a register that is not
// allowed in its slot (e.g. xzr as a destination).
uint32_t encode(const Instr& instr);

// Unpacks a halfword. Returns nullopt if it matches no instruction in the subset.
std::optional<Instr> decode(uint32_t word);

// Renders an instruction as assembly text, e.g. "add x0, x1, x2". Used by the
// emulator's register dump and by tests.
std::string toAssembly(const Instr& instr);

}  // namespace arm64
