// disasm - print machine code as assembly, one halfword per line.
//
//   disasm [file.bin]           raw machine code
//   disasm --armcom [file.com]  an ARMCOM file: disassembles the code segment
//                               and lists the footer records
//
// Halfwords that decode to no instruction in the subset are shown as data.
// Because 8-byte words (from .8byte) are indistinguishable from pairs of
// instructions, this is a best-effort view, useful for inspecting compiler
// output and the prebuilt runtime libraries.
#include <iomanip>

#include "shared/armcom.h"
#include "shared/isa.h"
#include "tools/cli.h"

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);
    return cli::runTool([&](std::ostream& out) {
        std::vector<uint8_t> bytes = cli::readBytes(args.positional.empty() ? "-" : args.positional[0]);
        arm64::ObjectFile object;
        if (args.has("--armcom")) {
            object = arm64::fromArmcom(bytes);
        } else {
            object.code = bytes;
        }

        for (size_t offset = 0; offset + 4 <= object.code.size(); offset += 4) {
            uint32_t word = 0;
            for (int i = 0; i < 4; ++i) word |= static_cast<uint32_t>(object.code[offset + i]) << (8 * i);
            out << std::setw(6) << std::setfill(' ') << offset << ": "
                << std::hex << std::setw(8) << std::setfill('0') << word << std::dec << "  ";
            if (auto instr = arm64::decode(word)) {
                out << arm64::toAssembly(*instr);
            } else {
                out << "(data " << static_cast<int32_t>(word) << ")";
            }
            out << '\n';
        }

        if (args.has("--armcom")) {
            for (uint64_t r : object.relocations) out << "REL " << r << '\n';
            for (const auto& s : object.imports) out << "ESR " << s.offset << ' ' << s.name << '\n';
            for (const auto& s : object.exports) out << "ESD " << s.offset << ' ' << s.name << '\n';
        }
    });
}
