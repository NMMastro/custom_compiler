// emulator.cc - stage 7: runs ARM64 machine code, one instruction at a time.
//
// See emulator.h for the machine model (memory size, startup registers, I/O).
#include "stages/7_run/emulator.h"

#include <iomanip>
#include <istream>
#include <ostream>
#include <sstream>

#include "shared/error.h"

namespace arm64 {

namespace {

using common::CompileError;

// Formats a value as "0x..." for messages and the register dump.
std::string hex(uint64_t value) {
    std::ostringstream s;
    s << "0x" << std::hex << value;
    return s.str();
}

// Every fatal condition ends here; the caller reports it as a crash.
[[noreturn]] void crash(const std::string& message) {
    throw CompileError("emulator", message);
}

}  // namespace

// Sets the startup registers described in emulator.h; sp starts at kStackTop.
Emulator::Emulator(std::istream& in, std::ostream& out)
    : in_(in), out_(out), memory_(kMemorySize, 0) {
    x_[29] = kStackTop;
    x_[30] = kReturnAddress;
}

// Copies the program in and points pc at its first instruction.
void Emulator::load(const std::vector<uint8_t>& program, uint64_t address) {
    if (address + program.size() > kMemorySize) crash("program does not fit in memory");

    std::copy(program.begin(), program.end(), memory_.begin() + static_cast<std::ptrdiff_t>(address));
    programEnd_ = address + program.size();
    pc_ = address;
}

// Places the "-a" array and passes it to wain in x0 and x1.
void Emulator::placeArray(const std::vector<int64_t>& values) {
    // Exactly at the end of the program (halfword aligned, not necessarily
    // word aligned): the runtime's init assumes the heap starts at
    // programEnd + 8 * length, so any padding here would overlap the heap.
    uint64_t base = programEnd_;
    for (size_t i = 0; i < values.size(); ++i) writeWord(base + 8 * i, static_cast<uint64_t>(values[i]));

    x_[0] = base;
    x_[1] = values.size();
}

// ---- memory ----------------------------------------------------------------

// Loads and stores must be 4-byte aligned and inside memory.
void Emulator::checkDataAddress(uint64_t address) const {
    if (address % 4 != 0) crash("unaligned memory access at " + hex(address));
    if (address + 8 > kMemorySize) crash("memory access out of range at " + hex(address));
}

// The 8-byte little-endian word at `address`.
uint64_t Emulator::readWord(uint64_t address) const {
    checkDataAddress(address);

    uint64_t value = 0;
    for (int i = 0; i < 8; ++i) value |= static_cast<uint64_t>(memory_[address + i]) << (8 * i);
    return value;
}

// Stores an 8-byte little-endian word at `address`.
void Emulator::writeWord(uint64_t address, uint64_t value) {
    checkDataAddress(address);

    for (int i = 0; i < 8; ++i) memory_[address + i] = static_cast<uint8_t>(value >> (8 * i));
}

// ---- registers -------------------------------------------------------------

// Register 31 means sp in the d and n slots, and xzr (always 0) in the m slot.
uint64_t Emulator::readSlotDN(uint32_t index) const { return index == kRegSpecial ? sp_ : x_[index]; }
uint64_t Emulator::readSlotM(uint32_t index) const { return index == kRegSpecial ? 0 : x_[index]; }

// Writes a destination register; 31 means sp.
void Emulator::writeSlotD(uint32_t index, uint64_t value) {
    if (index == kRegSpecial) sp_ = value; else x_[index] = value;
}

// cmp is "subs xzr, lhs, rhs": compute lhs - rhs and set the four flags.
void Emulator::compare(uint64_t lhs, uint64_t rhs) {
    uint64_t result = lhs - rhs;
    flagN_ = (result >> 63) != 0;
    flagZ_ = result == 0;
    flagC_ = lhs >= rhs;                                   // no borrow
    flagV_ = (((lhs ^ rhs) & (lhs ^ result)) >> 63) != 0;  // signed overflow
}

// Whether b.cond branches, given the flags set by the last cmp.
bool Emulator::conditionHolds(uint32_t cond) const {
    switch (cond) {
        case 0b0000: return flagZ_;                        // eq
        case 0b0001: return !flagZ_;                       // ne
        case 0b0010: return flagC_;                        // hs  (unsigned >=)
        case 0b0011: return !flagC_;                       // lo  (unsigned <)
        case 0b1000: return flagC_ && !flagZ_;             // hi  (unsigned >)
        case 0b1001: return !(flagC_ && !flagZ_);          // ls  (unsigned <=)
        case 0b1010: return flagN_ == flagV_;              // ge  (signed >=)
        case 0b1011: return flagN_ != flagV_;              // lt  (signed <)
        case 0b1100: return !flagZ_ && flagN_ == flagV_;   // gt  (signed >)
        case 0b1101: return !(!flagZ_ && flagN_ == flagV_);// le  (signed <=)
    }
    crash("unsupported condition code " + std::to_string(cond));
}

// ---- execution -------------------------------------------------------------

// The program ends by returning to the address x30 held at startup.
void Emulator::run(std::ostream* trace) {
    while (pc_ != kReturnAddress) step(trace);
}

// Fetch, decode and execute one instruction.
void Emulator::step(std::ostream* trace) {
    if (pc_ % 4 != 0) crash("pc is not halfword aligned: " + hex(pc_));
    if (pc_ + 4 > kMemorySize) crash("pc out of range: " + hex(pc_));

    // Fetch and decode.
    uint32_t word = 0;
    for (int i = 0; i < 4; ++i) word |= static_cast<uint32_t>(memory_[pc_ + i]) << (8 * i);
    std::optional<Instr> decoded = decode(word);
    if (!decoded) crash("invalid instruction " + hex(word) + " at pc " + hex(pc_));

    const Instr& instr = *decoded;
    if (trace) *trace << hex(pc_) << ": " << toAssembly(instr) << '\n';

    uint64_t nextPc = pc_ + 4;
    ++instructionCount_;

    // Execute.
    switch (instr.spec->form) {
        case Form::Rrr: {
            uint64_t n = readSlotDN(instr.n), m = readSlotM(instr.m);
            std::string_view op = instr.spec->mnemonic;
            uint64_t result;

            if (op == "add") result = n + m;
            else if (op == "sub") result = n - m;
            else if (op == "mul") result = n * m;
            else if (op == "smulh") {
                result = static_cast<uint64_t>((static_cast<__int128>(static_cast<int64_t>(n)) *
                                                static_cast<int64_t>(m)) >> 64);
            } else if (op == "umulh") {
                result = static_cast<uint64_t>((static_cast<unsigned __int128>(n) * m) >> 64);
            } else if (op == "sdiv") {
                // ARM64 defines x / 0 = 0 and INT64_MIN / -1 = INT64_MIN (no trap).
                int64_t sn = static_cast<int64_t>(n), sm = static_cast<int64_t>(m);
                if (sm == 0) result = 0;
                else if (sn == INT64_MIN && sm == -1) result = n;
                else result = static_cast<uint64_t>(sn / sm);
            } else {  // udiv
                result = m == 0 ? 0 : n / m;
            }

            writeSlotD(instr.d, result);
            break;
        }

        case Form::Cmp:
            compare(readSlotDN(instr.n), readSlotM(instr.m));
            break;

        case Form::RBranch:
            // Read the target before writing the link register: "blr x30" is
            // legal and must branch to the old x30.
            nextPc = readSlotDN(instr.n);
            if (instr.spec->mnemonic == "blr") x_[30] = pc_ + 4;
            break;

        case Form::Mem: {
            // The stdin and stdout addresses are I/O, not memory.
            uint64_t address = readSlotDN(instr.n) + static_cast<uint64_t>(instr.imm);
            if (instr.spec->mnemonic == "ldur") {
                uint64_t value;
                if (address == kStdinAddress) {
                    char c;
                    value = in_.get(c) ? static_cast<uint8_t>(c) : ~uint64_t{0};
                } else {
                    value = readWord(address);
                }
                writeSlotD(instr.d, value);
            } else {
                uint64_t value = readSlotDN(instr.d);
                if (address == kStdoutAddress) {
                    out_.put(static_cast<char>(value & 0xFF));
                } else {
                    writeWord(address, value);
                }
            }
            break;
        }

        case Form::PcLoad:
            writeSlotD(instr.d, readWord(pc_ + static_cast<uint64_t>(instr.imm)));
            break;

        case Form::Branch:
            nextPc = pc_ + static_cast<uint64_t>(instr.imm);
            break;

        case Form::CondBranch:
            if (conditionHolds(instr.cond)) nextPc = pc_ + static_cast<uint64_t>(instr.imm);
            break;
    }

    pc_ = nextPc;
}

// ---- register dump ---------------------------------------------------------

// Two columns of registers, then pc with the instruction it points at, then
// the flags (uppercase = set).
void Emulator::dumpRegisters(std::ostream& out) const {
    auto name = [](int i) {
        std::string s = "x" + std::to_string(i) + ":";
        return s + (i < 10 ? "  " : " ");
    };

    for (int i = 0; i < 15; ++i) {
        out << name(i) << hex(x_[i]) << "\t\t" << name(i + 16) << hex(x_[i + 16]) << '\n';
    }
    out << name(15) << hex(x_[15]) << "\t\t" << "sp:  " << hex(sp_) << '\n';

    out << "pc:  " << hex(pc_) << "\t\t" << "instr: ";
    if (pc_ == kReturnAddress) {
        out << "hlt";
    } else if (pc_ + 4 <= kMemorySize && pc_ % 4 == 0) {
        uint32_t word = 0;
        for (int i = 0; i < 4; ++i) word |= static_cast<uint32_t>(memory_[pc_ + i]) << (8 * i);
        if (auto instr = decode(word)) out << toAssembly(*instr); else out << hex(word);
    } else {
        out << "?";
    }
    out << '\n';

    out << "flags: " << (flagV_ ? 'V' : 'v') << (flagC_ ? 'C' : 'c') << (flagZ_ ? 'Z' : 'z')
        << (flagN_ ? 'N' : 'n') << '\n';
}

}  // namespace arm64
