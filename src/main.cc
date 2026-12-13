// main.cc - the `nccl` command: every way to use the toolchain, in one program.
//
// Compiling NCCL - runs the stages in src/stages/ through pipeline::compile():
//
//   nccl compile prog.nccl [-o prog.bin]   machine code, linked with the runtime
//   nccl compile --emit=WHAT prog.nccl     stop early and print one stage's output:
//       tokens   after 1 scan        one "KIND lexeme" line per token
//       tree     after 2 parse       the parse tree (.tree format)
//       typed    after 3 typecheck   the parse tree with types (.typed format)
//       asm      after 4 codegen     annotated ARM64 assembly
//       armcom   after 5 assemble    an ARMCOM object file
//       binary   after 6 link        raw machine code (the default)
//   nccl run prog.nccl [-a] [values...]
//       compile, link and run in the emulator: the program's output on stdout,
//       the register dump on stderr. Without -a the first two values go in x0
//       and x1; with -a they are passed as an array.
//
// Working with ARM64 directly - assembly you wrote, object files, binaries:
//
//   nccl asm [--armcom|--tokens|--symbols] [file.asm]       stage 5 on its own
//   nccl link [--strip] [--symbols] a.com b.com ...         stage 6 on its own
//   nccl emu [-a] prog.bin [values...] [--quiet|--trace|--count]   stage 7 on its own
//   nccl disasm [--armcom] [file]                           machine code → assembly
//
// A missing file argument (or "-") means stdin. --runtime=DIR says where
// print.com and alloc.com live (default: ../runtime next to the executable).
//
// Errors follow one contract: "ERROR: <stage>: <detail>" on stderr, nothing on
// stdout, exit status 1. Bad usage prints the usage and exits 2.
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "pipeline.h"
#include "shared/armcom.h"
#include "shared/error.h"
#include "shared/isa.h"
#include "shared/parse_tree.h"
#include "shared/token.h"
#include "stages/5_assemble/asm_lexer.h"
#include "stages/5_assemble/assembler.h"
#include "stages/6_link/linker.h"
#include "stages/7_run/emulator.h"

namespace {

using common::CompileError;
using pipeline::Stage;

constexpr const char* kUsage =
    "usage:\n"
    "  nccl compile [--emit=tokens|tree|typed|asm|armcom|binary] [-o FILE] prog.nccl\n"
    "  nccl run prog.nccl [-a] [values...]\n"
    "  nccl asm [--armcom|--tokens|--symbols] [file.asm]\n"
    "  nccl link [--strip] [--symbols] file.com...\n"
    "  nccl emu [-a] prog.bin [values...] [--quiet] [--trace] [--count]\n"
    "  nccl disasm [--armcom] [file]\n"
    "options: --runtime=DIR (where print.com and alloc.com live)\n";

// Prints the usage text; returns the exit status for bad usage.
int usage() {
    std::cerr << kUsage;
    return 2;
}

// ---- command-line plumbing ------------------------------------------------------

// The arguments after the command name, split into flags ("--x", "--x=value")
// and positional arguments (everything else, in order).
struct Args {
    std::vector<std::string> flags;
    std::vector<std::string> positional;

    // Sorts argv[first..] into flags and positional arguments.
    Args(int argc, char** argv, int first) {
        for (int i = first; i < argc; ++i) {
            std::string arg = argv[i];
            (arg.rfind("--", 0) == 0 ? flags : positional).push_back(arg);
        }
    }

    // True if the exact flag (e.g. "--strip") was given.
    bool has(const std::string& flag) const {
        for (const std::string& f : flags) if (f == flag) return true;
        return false;
    }

    // "--name=value" → value; "" if absent.
    std::string value(const std::string& name) const {
        for (const std::string& f : flags) {
            if (f.rfind(name + "=", 0) == 0) return f.substr(name.size() + 1);
        }
        return "";
    }

    // Removes a positional "-a"; true if it was there.
    bool takeArrayFlag() {
        for (size_t i = 0; i < positional.size(); ++i) {
            if (positional[i] == "-a") {
                positional.erase(positional.begin() + static_cast<long>(i));
                return true;
            }
        }
        return false;
    }

    // Removes "-o FILE" from the positional arguments and returns FILE.
    std::string takeOutputPath() {
        for (size_t i = 0; i + 1 < positional.size(); ++i) {
            if (positional[i] == "-o") {
                std::string path = positional[i + 1];
                positional.erase(positional.begin() + static_cast<long>(i), positional.begin() + static_cast<long>(i) + 2);
                return path;
            }
        }
        return "";
    }

    // The single input file, or "-" (stdin) if none was given.
    std::string inputPath() const { return positional.empty() ? "-" : positional[0]; }
};

// Reads a whole file, or stdin when path is "-".
std::string readAll(const std::string& path) {
    if (path == "-") return std::string(std::istreambuf_iterator<char>(std::cin), {});

    std::ifstream file(path, std::ios::binary);
    if (!file) throw CompileError("cli", "cannot open '" + path + "'");
    return std::string(std::istreambuf_iterator<char>(file), {});
}

// readAll, as bytes, for binary files.
std::vector<uint8_t> readBytes(const std::string& path) {
    std::string text = readAll(path);
    return std::vector<uint8_t>(text.begin(), text.end());
}

// Writes raw bytes (machine code, ARMCOM) to a stream.
void writeBytes(std::ostream& out, const std::vector<uint8_t>& bytes) {
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// A command-line number: decimal, or hex with a 0x prefix.
int64_t parseValue(const std::string& text) {
    try {
        size_t used = 0;
        int64_t value = std::stoll(text, &used, 0);  // base 0: decimal, or 0x hex
        if (used != text.size()) throw std::invalid_argument(text);
        return value;
    } catch (const std::exception&) {
        throw CompileError("cli", "bad argument value '" + text + "'");
    }
}

// Prints "ERROR: <error>" and returns the exit status for a failure.
int reportError(const std::string& error) {
    std::cerr << "ERROR: " << error << '\n';
    return 1;
}

// Runs `body`, buffering its output so that a failure part-way through leaves
// stdout empty, then writes the output to `path` (or stdout if empty).
int runBuffered(const std::function<void(std::ostream&)>& body, const std::string& path = "") {
    std::ostringstream buffer;
    try {
        body(buffer);
    } catch (const CompileError& e) {
        return reportError(e.what());
    }

    if (path.empty()) {
        std::cout << buffer.str();
        return 0;
    }

    std::ofstream file(path, std::ios::binary);
    if (!file || !(file << buffer.str())) return reportError("cli: cannot write '" + path + "'");
    return 0;
}

// The runtime libraries, in link order: alloc.com must be last because its heap
// begins where the program ends.
std::vector<arm64::ObjectFile> loadRuntime(const Args& args, const char* argv0) {
    std::string dir = args.value("--runtime");
    if (dir.empty()) {
        std::string self = argv0;
        size_t slash = self.find_last_of('/');
        dir = (slash == std::string::npos ? "." : self.substr(0, slash)) + "/../runtime";
    }

    std::vector<arm64::ObjectFile> libraries;
    for (const char* lib : {"print.com", "alloc.com"}) {
        libraries.push_back(arm64::fromArmcom(readBytes(dir + "/" + lib)));
    }
    return libraries;
}

// ---- nccl compile ------------------------------------------------------------------

// Runs the pipeline up to the stage --emit names, then prints that stage's output.
int compileCommand(Args args, const char* argv0) {
    std::string outputPath = args.takeOutputPath();
    std::string emit = args.value("--emit");
    if (emit.empty()) emit = "binary";

    Stage stopAfter;
    if (emit == "tokens") stopAfter = Stage::Scan;
    else if (emit == "tree") stopAfter = Stage::Parse;
    else if (emit == "typed") stopAfter = Stage::TypeCheck;
    else if (emit == "asm") stopAfter = Stage::CodeGen;
    else if (emit == "armcom") stopAfter = Stage::Assemble;
    else if (emit == "binary") stopAfter = Stage::Link;
    else return usage();
    if (args.positional.size() > 1) return usage();

    pipeline::Result result;
    try {
        pipeline::Options options;
        options.stopAfter = stopAfter;
        if (stopAfter >= Stage::Link) options.runtime = loadRuntime(args, argv0);
        result = pipeline::compile(readAll(args.inputPath()), options);
    } catch (const CompileError& e) {   // unreadable file or runtime library
        return reportError(e.what());
    }
    if (!result.ok()) return reportError(result.error);

    return runBuffered([&](std::ostream& out) {
        switch (stopAfter) {
            case Stage::Scan:      common::writeTokens(out, result.tokens); break;
            case Stage::Parse:     common::writeTree(out, *result.tree, false); break;
            case Stage::TypeCheck: common::writeTree(out, *result.tree, true); break;
            case Stage::CodeGen:   out << result.assembly; break;
            case Stage::Assemble:  writeBytes(out, arm64::toArmcom(result.object)); break;
            case Stage::Link:      writeBytes(out, result.program.code); break;
            case Stage::Run:       break;  // not reachable from --emit
        }
    }, outputPath);
}

// ---- nccl run ------------------------------------------------------------------------

// Runs all seven stages, streaming the program's input and output through the
// terminal. Exits 1 if the program crashed.
int runCommand(Args args, const char* argv0) {
    bool arrayMode = args.takeArrayFlag();
    if (args.positional.empty()) return usage();

    pipeline::Result result;
    try {
        pipeline::Options options;
        options.stopAfter = Stage::Run;
        options.runtime = loadRuntime(args, argv0);
        for (size_t i = 1; i < args.positional.size(); ++i) options.args.push_back(parseValue(args.positional[i]));
        options.arrayMode = arrayMode;
        options.input = &std::cin;
        options.output = &std::cout;   // stream the program's output as it runs
        result = pipeline::compile(readAll(args.positional[0]), options);
    } catch (const CompileError& e) {
        return reportError(e.what());
    }
    if (!result.ok()) return reportError(result.error);

    const pipeline::RunResult& run = result.run;
    std::cout.flush();
    if (run.crashed) std::cerr << "ERROR: " << run.crashMessage << '\n';
    std::cerr << run.registerDump;
    std::cerr << (run.crashed ? "Program crashed.\n" : "Program exited normally.\n");
    return run.crashed ? 1 : 0;
}

// ---- nccl asm ------------------------------------------------------------------------

// Assembles hand-written assembly: raw machine code by default, or an ARMCOM
// object, the token list, or the label table.
int asmCommand(const Args& args) {
    return runBuffered([&](std::ostream& out) {
        std::vector<common::Token> tokens = arm64::tokenizeAssembly(readAll(args.inputPath()));
        if (args.has("--tokens")) {
            common::writeTokens(out, tokens);
            return;
        }

        arm64::SymbolTable symbols;
        arm64::ObjectFile object = arm64::assemble(tokens, &symbols);
        if (args.has("--symbols")) {
            for (const auto& [name, address] : symbols) std::cerr << name << ' ' << address << '\n';
        }
        writeBytes(out, args.has("--armcom") ? arm64::toArmcom(object) : object.code);
    });
}

// ---- nccl link -----------------------------------------------------------------------

// Links ARMCOM files in argument order (put alloc.com last). Writes ARMCOM, or
// with --strip raw machine code, which requires every import to be resolved.
int linkCommand(const Args& args) {
    if (args.positional.empty()) return usage();

    return runBuffered([&](std::ostream& out) {
        std::vector<arm64::ObjectFile> objects;
        for (const std::string& path : args.positional) {
            std::vector<uint8_t> bytes = readBytes(path);
            if (!arm64::isArmcom(bytes)) throw CompileError("link", "'" + path + "' is not an ARMCOM file");
            objects.push_back(arm64::fromArmcom(bytes));
        }

        arm64::ObjectFile linked = arm64::link(objects);
        if (args.has("--symbols")) {
            for (const auto& s : linked.exports) std::cerr << s.name << ' ' << s.offset << '\n';
            for (const auto& s : linked.imports) std::cerr << s.name << " (unresolved, used at " << s.offset << ")\n";
        }

        if (args.has("--strip")) {
            arm64::requireFullyLinked(linked);
            writeBytes(out, linked.code);
        } else {
            writeBytes(out, arm64::toArmcom(linked));
        }
    });
}

// ---- nccl emu ------------------------------------------------------------------------

// Runs a raw machine-code file. The register dump is printed even after a
// crash, so the crash can be diagnosed.
int emuCommand(Args args) {
    bool arrayMode = args.takeArrayFlag();
    if (args.positional.empty()) return usage();

    arm64::Emulator emulator(std::cin, std::cout);
    int status = 0;
    try {
        emulator.load(readBytes(args.positional[0]));

        std::vector<int64_t> values;
        for (size_t i = 1; i < args.positional.size(); ++i) values.push_back(parseValue(args.positional[i]));
        if (arrayMode) {
            emulator.placeArray(values);
        } else {
            if (values.size() > 2) throw CompileError("cli", "at most two register values (x0, x1)");
            for (size_t i = 0; i < values.size(); ++i) emulator.setReg(static_cast<int>(i), static_cast<uint64_t>(values[i]));
        }

        emulator.run(args.has("--trace") ? &std::cerr : nullptr);
    } catch (const CompileError& e) {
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

// ---- nccl disasm ---------------------------------------------------------------------

// One 4-byte word per line. Words that decode to no instruction are shown as
// data; since .8byte words look like pairs of instructions, this is a
// best-effort view. With --armcom the footer records are listed too.
int disasmCommand(const Args& args) {
    return runBuffered([&](std::ostream& out) {
        std::vector<uint8_t> bytes = readBytes(args.inputPath());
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

}  // namespace

// Dispatches on the command name (argv[1]).
int main(int argc, char** argv) {
    if (argc < 2) return usage();
    std::string command = argv[1];
    Args args(argc, argv, 2);

    if (command == "compile") return compileCommand(args, argv[0]);
    if (command == "run") return runCommand(args, argv[0]);
    if (command == "asm") return asmCommand(args);
    if (command == "link") return linkCommand(args);
    if (command == "emu") return emuCommand(args);
    if (command == "disasm") return disasmCommand(args);
    return usage();
}
