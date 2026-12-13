// emu - run an ARM64 program.
//
//   emu prog.bin [x0 [x1]]        run with x0 and x1 preset (decimal or 0x hex)
//   emu -a prog.bin v1 v2 ...     place the values in an array after the
//                                 program; x0 = its address, x1 = its length
//   emu --quiet ...               suppress the register dump
//   emu --trace ...               print every executed instruction to stderr
//   emu --count ...               print the instruction count to stderr
//
// The program's memory-mapped output goes to stdout; the register dump and
// diagnostics go to stderr. Exit status is 0 if the program returned to the
// loader normally, 1 if it crashed (the dump is still printed).
#include <iostream>

#include "stages/7_run/emulator.h"
#include "tools/cli.h"

namespace {

int64_t parseValue(const std::string& text) {
    try {
        size_t used = 0;
        int64_t value = std::stoll(text, &used, 0);  // base 0: decimal, 0x hex
        if (used != text.size()) throw std::invalid_argument(text);
        return value;
    } catch (const std::exception&) {
        throw common::CompileError("emu", "bad argument value '" + text + "'");
    }
}

}  // namespace

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);
    bool arrayMode = !args.positional.empty() && args.positional[0] == "-a";
    if (arrayMode) args.positional.erase(args.positional.begin());
    if (args.positional.empty()) {
        std::cerr << "usage: emu [-a] prog.bin [values...]\n";
        return 2;
    }

    arm64::Emulator emulator(std::cin, std::cout);
    int status = 0;
    try {
        emulator.load(cli::readBytes(args.positional[0]));
        std::vector<int64_t> values;
        for (size_t i = 1; i < args.positional.size(); ++i) values.push_back(parseValue(args.positional[i]));
        if (arrayMode) {
            emulator.placeArray(values);
        } else {
            if (values.size() > 2) throw common::CompileError("emu", "at most two register values (x0, x1)");
            for (size_t i = 0; i < values.size(); ++i) emulator.setReg(static_cast<int>(i), static_cast<uint64_t>(values[i]));
        }
        emulator.run(args.has("--trace") ? &std::cerr : nullptr);
    } catch (const common::CompileError& e) {
        std::cout.flush();
        std::cerr << "ERROR: " << e.what() << '\n';
        status = 1;
    }

    std::cout.flush();
    if (!args.has("--quiet")) {
        emulator.dumpRegisters(std::cerr);
        std::cerr << (status == 0 ? "Program exited normally.\n" : "Program crashed.\n");
    }
    if (args.has("--count")) std::cerr << "instructions: " << emulator.instructionCount() << '\n';
    return status;
}
