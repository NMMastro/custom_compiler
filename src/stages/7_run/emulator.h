// emulator.h - an emulator for the ARM64 subset.
//
// The machine model matches the reference emulator, so programs, tests, and
// transcripts produced with it run unchanged:
//
//   memory     a flat 16 MiB byte array; the program is loaded at address 0
//   registers  x0..x30, sp, pc, and the NZCV condition flags
//   startup    sp = x29 = 0x1000000 (top of memory); x30 = 0xfffffe4, a
//              sentinel "return to the loader" address. When pc reaches the
//              sentinel the program has finished (the reference emulator keeps a
//              hlt instruction there).
//   arguments  either x0 and x1 are set directly, or an array of words is
//              placed right after the program with x0 = its address and
//              x1 = its length (the "-a" mode). The runtime's heap allocator
//              relies on this placement: it starts the heap at
//              end-of-program + 8 * x1.
//   I/O        memory-mapped: a load from 0xc000000000010000 reads one byte
//              from stdin (or -1 at end of file); a store to 0xc000000000010008
//              writes the low byte to stdout.
//
// Fatal conditions - unaligned or out-of-range memory access, executing a
// word that decodes to no instruction, an unaligned pc - throw CompileError
// with stage "emulator". Dereferencing NCCL's NULL (-65536) lands out of range,
// which is how a NULL dereference "crashes" as the NCCL spec requires.
#pragma once

#include <array>
#include <cstdint>
#include <iosfwd>
#include <vector>

#include "shared/isa.h"

namespace arm64 {

// One machine: memory, registers and flags. Load a program, then run() it.
class Emulator {
public:
    static constexpr uint64_t kMemorySize = 0x1000000;       // 16 MiB
    static constexpr uint64_t kStackTop = kMemorySize;       // initial sp and x29
    static constexpr uint64_t kReturnAddress = 0xfffffe4;    // initial x30; reaching it halts
    static constexpr uint64_t kStdinAddress = 0xc000000000010000;
    static constexpr uint64_t kStdoutAddress = 0xc000000000010008;

    // `in` and `out` back the memory-mapped I/O addresses.
    Emulator(std::istream& in, std::ostream& out);

    // Copies a program into memory at `address` (0 for a normal program).
    void load(const std::vector<uint8_t>& program, uint64_t address = 0);

    // Stores `values` as 8-byte words immediately after the loaded program,
    // and sets x0 to that address and x1 to the count.
    void placeArray(const std::vector<int64_t>& values);

    // Register access: x0..x30, plus read-only sp and pc.
    uint64_t reg(int index) const { return x_[index]; }   // 0..30
    void setReg(int index, uint64_t value) { x_[index] = value; }
    uint64_t sp() const { return sp_; }
    uint64_t pc() const { return pc_; }

    // Runs from pc until it reaches kReturnAddress. Throws on a crash.
    // If `trace` is set, every executed instruction is written to it.
    void run(std::ostream* trace = nullptr);

    // Number of instructions executed so far.
    uint64_t instructionCount() const { return instructionCount_; }

    // Prints the register dump in the reference emulator's format.
    void dumpRegisters(std::ostream& out) const;

    // 8-byte memory access. Throws on an unaligned or out-of-range address.
    uint64_t readWord(uint64_t address) const;
    void writeWord(uint64_t address, uint64_t value);

private:
    // Executes the instruction at pc and advances pc.
    void step(std::ostream* trace);

    // Register slots, where register number 31 means sp or xzr (see isa.h).
    uint64_t readSlotDN(uint32_t index) const;   // 31 → sp
    uint64_t readSlotM(uint32_t index) const;    // 31 → xzr
    void writeSlotD(uint32_t index, uint64_t value);

    // cmp sets the flags; b.cond reads them.
    void compare(uint64_t lhs, uint64_t rhs);
    bool conditionHolds(uint32_t cond) const;

    // Throws unless a load or store at `address` is allowed.
    void checkDataAddress(uint64_t address) const;

    std::istream& in_;
    std::ostream& out_;
    std::vector<uint8_t> memory_;
    std::array<uint64_t, 31> x_{};
    uint64_t sp_ = kStackTop;
    uint64_t pc_ = 0;
    bool flagN_ = false, flagZ_ = false, flagC_ = false, flagV_ = false;
    uint64_t programEnd_ = 0;
    uint64_t instructionCount_ = 0;
};

}  // namespace arm64
