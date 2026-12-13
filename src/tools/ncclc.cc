// ncclc - the NCCL compiler driver: source in, machine code (or any
// intermediate) out, all stages run in memory.
//
//   ncclc prog.nccl                    ARM64 assembly on stdout
//   ncclc --emit-tokens prog.nccl      stop after scanning
//   ncclc --emit-tree  prog.nccl      stop after parsing
//   ncclc --emit-typed prog.nccl      stop after type checking
//   ncclc --emit-armcom prog.nccl      assemble to an ARMCOM object file
//   ncclc --link prog.nccl             link with the runtime; raw binary out
//   ncclc --run prog.nccl [-a] [v...]  link and run in the emulator; program
//                                      output on stdout, register dump on stderr
//   --runtime=DIR                      where print.com and alloc.com live
//                                      (default: ../runtime relative to ncclc)
//   -o FILE                            write the output there instead of stdout
#include <fstream>
#include <iostream>
#include <sstream>

#include "arm64/armcom.h"
#include "arm64/assembler.h"
#include "arm64/emulator.h"
#include "arm64/linker.h"
#include "common/parse_tree.h"
#include "common/token.h"
#include "tools/cli.h"
#include "nccl/codegen.h"
#include "nccl/lexer.h"
#include "nccl/slr_parser.h"
#include "nccl/type_checker.h"

namespace {

std::string dirOf(const std::string& path) {
    size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? "." : path.substr(0, slash);
}

// Locates the runtime libraries: --runtime=DIR, else next to the executable.
std::string runtimeDir(const cli::Args& args, const char* argv0) {
    for (const std::string& flag : args.flags) {
        if (flag.rfind("--runtime=", 0) == 0) return flag.substr(10);
    }
    return dirOf(argv0) + "/../runtime";
}

arm64::ObjectFile linkWithRuntime(const arm64::ObjectFile& program, const std::string& runtime) {
    // alloc.com must be last: its heap starts where the program ends.
    std::vector<arm64::ObjectFile> objects{program};
    for (const char* lib : {"print.com", "alloc.com"}) {
        objects.push_back(arm64::fromArmcom(cli::readBytes(runtime + "/" + lib)));
    }
    arm64::ObjectFile linked = arm64::link(objects);
    arm64::requireFullyLinked(linked);
    return linked;
}

int64_t parseValue(const std::string& text) {
    try {
        size_t used = 0;
        int64_t value = std::stoll(text, &used, 0);
        if (used != text.size()) throw std::invalid_argument(text);
        return value;
    } catch (const std::exception&) {
        throw common::CompileError("ncclc", "bad argument value '" + text + "'");
    }
}

}  // namespace

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);

    // "-o FILE" and "-a" are the only single-dash options.
    std::string outputPath;
    bool arrayMode = false;
    std::vector<std::string> positional;
    for (size_t i = 0; i < args.positional.size(); ++i) {
        if (args.positional[i] == "-o" && i + 1 < args.positional.size()) outputPath = args.positional[++i];
        else if (args.positional[i] == "-a") arrayMode = true;
        else positional.push_back(args.positional[i]);
    }
    if (positional.empty()) {
        std::cerr << "usage: ncclc [--emit-tokens|--emit-tree|--emit-typed|--emit-armcom|--link|--run] "
                     "[--runtime=DIR] [-o FILE] prog.nccl [-a] [values...]\n";
        return 2;
    }

    std::ofstream file;
    if (!outputPath.empty()) file.open(outputPath, std::ios::binary);
    std::ostream& out = outputPath.empty() ? std::cout : file;

    int status = 0;
    try {
        // ---- the front end, stage by stage, in memory ------------------------
        std::string source = cli::readAll(positional[0]);
        std::vector<common::Token> tokens = nccl::scan(source);
        if (args.has("--emit-tokens")) { common::writeTokens(out, tokens); return 0; }

        std::unique_ptr<common::Node> tree = nccl::parse(tokens);
        if (args.has("--emit-tree")) { common::writeTree(out, *tree, false); return 0; }

        nccl::typeCheck(*tree);
        if (args.has("--emit-typed")) { common::writeTree(out, *tree, true); return 0; }

        std::string assembly = nccl::generate(*tree);
        if (!args.has("--emit-armcom") && !args.has("--link") && !args.has("--run")) { out << assembly; return 0; }

        // ---- the back end ------------------------------------------------------
        arm64::ObjectFile object = arm64::assemble(assembly);
        if (args.has("--emit-armcom")) { cli::writeBytes(out, arm64::toArmcom(object)); return 0; }

        arm64::ObjectFile linked = linkWithRuntime(object, runtimeDir(args, argv[0]));
        if (args.has("--link")) { cli::writeBytes(out, linked.code); return 0; }

        // ---- --run: execute in the emulator ----------------------------------------
        std::vector<int64_t> values;
        for (size_t i = 1; i < positional.size(); ++i) values.push_back(parseValue(positional[i]));
        arm64::Emulator emulator(std::cin, out);
        emulator.load(linked.code);
        if (arrayMode) {
            emulator.placeArray(values);
        } else {
            for (size_t i = 0; i < values.size() && i < 2; ++i) emulator.setReg(static_cast<int>(i), static_cast<uint64_t>(values[i]));
        }
        try {
            emulator.run();
        } catch (const common::CompileError& e) {
            out.flush();
            std::cerr << "ERROR: " << e.what() << '\n';
            status = 1;
        }
        out.flush();
        emulator.dumpRegisters(std::cerr);
        std::cerr << (status == 0 ? "Program exited normally.\n" : "Program crashed.\n");
    } catch (const common::CompileError& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
    return status;
}
