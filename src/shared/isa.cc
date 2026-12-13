// isa.cc - the ARM64 instruction table, and encode()/decode() built on it.
//
// See isa.h for the bit layout of each instruction form.
#include "shared/isa.h"

#include <array>

#include "shared/error.h"

namespace arm64 {

namespace {

using common::CompileError;

// Positions the opcode fields named in the isa.h diagram.
constexpr uint32_t op11(uint32_t bits) { return bits << 21; }
constexpr uint32_t fn6(uint32_t bits) { return bits << 10; }

// Masks selecting the opcode bits of each form, for decoding.
constexpr uint32_t kMaskRrr        = 0xFFE0FC00;  // opcode11 + fn6
constexpr uint32_t kMaskCmp        = 0xFFE0FC1F;  // ... + d == 11111
constexpr uint32_t kMaskRBranch    = 0xFFFFFC1F;  // ... + m == 11111, d == 0
constexpr uint32_t kMaskMem        = 0xFFE00C00;  // opcode11 + the two zero bits
constexpr uint32_t kMaskPcLoad     = 0xFF000000;
constexpr uint32_t kMaskBranch     = 0xFC000000;
constexpr uint32_t kMaskCondBranch = 0xFF000010;  // opcode8 + the zero bit above cond

// The instruction table. Order only matters for decoding ties, and there are none.
constexpr std::array<InstrSpec, 15> kInstrs{{
    {"add",    Form::Rrr,        op11(0b10001011001) | fn6(0b011000), kMaskRrr},
    {"sub",    Form::Rrr,        op11(0b11001011001) | fn6(0b011000), kMaskRrr},
    {"mul",    Form::Rrr,        op11(0b10011011000) | fn6(0b011111), kMaskRrr},
    {"smulh",  Form::Rrr,        op11(0b10011011010) | fn6(0b011111), kMaskRrr},
    {"umulh",  Form::Rrr,        op11(0b10011011110) | fn6(0b011111), kMaskRrr},
    {"sdiv",   Form::Rrr,        op11(0b10011010110) | fn6(0b000011), kMaskRrr},
    {"udiv",   Form::Rrr,        op11(0b10011010110) | fn6(0b000010), kMaskRrr},
    {"cmp",    Form::Cmp,        op11(0b11101011001) | fn6(0b011000) | 0b11111, kMaskCmp},
    {"br",     Form::RBranch,    op11(0b11010110000) | (0b11111u << 16), kMaskRBranch},
    {"blr",    Form::RBranch,    op11(0b11010110001) | (0b11111u << 16), kMaskRBranch},
    {"ldur",   Form::Mem,        op11(0b11111000010), kMaskMem},
    {"stur",   Form::Mem,        op11(0b11111000000), kMaskMem},
    {"ldr",    Form::PcLoad,     0b01011000u << 24, kMaskPcLoad},
    {"b",      Form::Branch,     0b000101u << 26, kMaskBranch},
    {"b.cond", Form::CondBranch, 0b01010100u << 24, kMaskCondBranch},
}};

// Condition codes: name, and its 4-bit encoding. Signed comparisons use
// ge/lt/gt/le; unsigned ones use hs/lo/hi/ls ("higher or same", "lower", ...).
struct Condition { std::string_view name; uint32_t code; };

constexpr std::array<Condition, 10> kConditions{{
    {"eq", 0b0000}, {"ne", 0b0001},
    {"hs", 0b0010}, {"lo", 0b0011},
    {"hi", 0b1000}, {"ls", 0b1001},
    {"ge", 0b1010}, {"lt", 0b1011},
    {"gt", 0b1100}, {"le", 0b1101},
}};

// Interprets the low `bits` bits of `value` as a two's complement integer.
int64_t signExtend(uint32_t value, int bits) {
    uint32_t mask = (1u << bits) - 1;
    int64_t v = value & mask;
    if (v & (1u << (bits - 1))) v -= int64_t{1} << bits;
    return v;
}

// Throws if a register number does not fit in a 5-bit slot.
void checkReg(uint32_t reg, const char* slot, const Instr& instr) {
    if (reg > kRegSpecial) {
        throw CompileError("assembler", std::string("register number out of range in ") +
                                            slot + " slot of " + std::string(instr.spec->mnemonic));
    }
}

// Validates an immediate against its form's range and alignment, and returns
// the field value to store (bytes / multiple), masked to `bits` bits.
uint32_t checkImm(const Instr& instr, int bits) {
    ImmRange range = immRange(instr.spec->form);
    std::string name(instr.spec->mnemonic);

    if (instr.imm % range.multiple != 0) {
        throw CompileError("assembler", "immediate for " + name + " must be a multiple of " +
                                            std::to_string(range.multiple));
    }
    if (instr.imm < range.min || instr.imm > range.max) {
        throw CompileError("assembler", "immediate " + std::to_string(instr.imm) +
                                            " out of range for " + name + " (" +
                                            std::to_string(range.min) + ".." +
                                            std::to_string(range.max) + ")");
    }

    int64_t field = instr.imm / range.multiple;
    return static_cast<uint32_t>(field) & ((1u << bits) - 1);
}

}  // namespace

// Linear search: the table has only 15 entries.
const InstrSpec* findInstr(std::string_view mnemonic) {
    for (const InstrSpec& spec : kInstrs) {
        if (spec.mnemonic == mnemonic) return &spec;
    }
    return nullptr;
}

// Name → 4-bit code, e.g. "lt" → 0b1011.
std::optional<uint32_t> findCondition(std::string_view name) {
    for (const Condition& c : kConditions) {
        if (c.name == name) return c.code;
    }
    return std::nullopt;
}

// 4-bit code → name; "??" for a code outside the subset.
std::string_view conditionName(uint32_t code) {
    for (const Condition& c : kConditions) {
        if (c.code == code) return c.name;
    }
    return "??";
}

// The range and alignment each immediate field allows, in bytes.
ImmRange immRange(Form form) {
    switch (form) {
        case Form::Mem:        return {-256, 255, 1};                      // imm9, bytes
        case Form::PcLoad:
        case Form::CondBranch: return {-(1 << 20), (1 << 20) - 4, 4};      // imm19 halfwords
        case Form::Branch:     return {-(1 << 27), (1 << 27) - 4, 4};      // imm26 halfwords
        default:               return {0, 0, 1};
    }
}

// Starts from the opcode bits and ORs in each operand field, checking every
// register and immediate first.
uint32_t encode(const Instr& instr) {
    if (instr.spec == nullptr) throw CompileError("assembler", "cannot encode an empty instruction");
    uint32_t word = instr.spec->fixed;

    switch (instr.spec->form) {
        case Form::Rrr:
            checkReg(instr.d, "d", instr);
            checkReg(instr.n, "n", instr);
            checkReg(instr.m, "m", instr);
            return word | (instr.m << 16) | (instr.n << 5) | instr.d;

        case Form::Cmp:
            checkReg(instr.n, "n", instr);
            checkReg(instr.m, "m", instr);
            return word | (instr.m << 16) | (instr.n << 5);

        case Form::RBranch:
            checkReg(instr.n, "n", instr);
            return word | (instr.n << 5);

        case Form::Mem:
            checkReg(instr.d, "d", instr);
            checkReg(instr.n, "n", instr);
            return word | (checkImm(instr, 9) << 12) | (instr.n << 5) | instr.d;

        case Form::PcLoad:
            checkReg(instr.d, "d", instr);
            return word | (checkImm(instr, 19) << 5) | instr.d;

        case Form::Branch:
            return word | checkImm(instr, 26);

        case Form::CondBranch:
            if (instr.cond > 0xF) throw CompileError("assembler", "invalid condition code");
            return word | (checkImm(instr, 19) << 5) | instr.cond;
    }
    throw CompileError("assembler", "unknown instruction form");
}

// Finds the table entry whose opcode bits match, then pulls each operand field
// back out. PC-relative immediates are stored in halfwords, so they are
// multiplied by 4 to get bytes.
std::optional<Instr> decode(uint32_t word) {
    for (const InstrSpec& spec : kInstrs) {
        if ((word & spec.mask) != spec.fixed) continue;

        Instr instr;
        instr.spec = &spec;
        switch (spec.form) {
            case Form::Rrr:
                instr.d = word & 0x1F;
                instr.n = (word >> 5) & 0x1F;
                instr.m = (word >> 16) & 0x1F;
                break;

            case Form::Cmp:
                instr.n = (word >> 5) & 0x1F;
                instr.m = (word >> 16) & 0x1F;
                break;

            case Form::RBranch:
                instr.n = (word >> 5) & 0x1F;
                break;

            case Form::Mem:
                instr.d = word & 0x1F;
                instr.n = (word >> 5) & 0x1F;
                instr.imm = signExtend(word >> 12, 9);
                break;

            case Form::PcLoad:
                instr.d = word & 0x1F;
                instr.imm = signExtend(word >> 5, 19) * 4;
                break;

            case Form::Branch:
                instr.imm = signExtend(word, 26) * 4;
                break;

            case Form::CondBranch:
                instr.cond = word & 0xF;
                instr.imm = signExtend(word >> 5, 19) * 4;
                break;
        }
        return instr;
    }
    return std::nullopt;
}

// Register 31 prints as "sp" in the d/n slots and "xzr" in the m slot.
std::string toAssembly(const Instr& instr) {
    auto dn = [](uint32_t r) { return r == kRegSpecial ? std::string("sp") : "x" + std::to_string(r); };
    auto m = [](uint32_t r) { return r == kRegSpecial ? std::string("xzr") : "x" + std::to_string(r); };
    std::string name(instr.spec->mnemonic);

    switch (instr.spec->form) {
        case Form::Rrr:        return name + " " + dn(instr.d) + ", " + dn(instr.n) + ", " + m(instr.m);
        case Form::Cmp:        return name + " " + dn(instr.n) + ", " + m(instr.m);
        case Form::RBranch:    return name + " " + dn(instr.n);
        case Form::Mem:        return name + " " + dn(instr.d) + ", [" + dn(instr.n) + ", " +
                                      std::to_string(instr.imm) + "]";
        case Form::PcLoad:     return name + " " + dn(instr.d) + ", " + std::to_string(instr.imm);
        case Form::Branch:     return name + " " + std::to_string(instr.imm);
        case Form::CondBranch: return "b." + std::string(conditionName(instr.cond)) + " " +
                                      std::to_string(instr.imm);
    }
    return name;
}

}  // namespace arm64
