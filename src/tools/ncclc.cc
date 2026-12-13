// ncclc - the NCCL compiler driver: source in, machine code (or any
// intermediate) out. The stages themselves are chained by pipeline::compile();
// this file only turns flags into pipeline options and prints the result.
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

#include "pipeline.h"
#include "shared/armcom.h"
#include "shared/parse_tree.h"
#include "shared/token.h"
#include "tools/cli.h"

namespace {

using pipeline::Stage;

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

// print.com then alloc.com: alloc must be last, since its heap starts where
// the program ends.
std::vector<arm64::ObjectFile> loadRuntime(const std::string& dir) {
    std::vector<arm64::ObjectFile> libraries;
    for (const char* lib : {"print.com", "alloc.com"}) {
        libraries.push_back(arm64::fromArmcom(cli::readBytes(dir + "/" + lib)));
    }
    return libraries;
}

// Which stage the flags ask to stop after. Plain "ncclc prog.nccl" stops after
// code generation and prints the assembly.
Stage stopAfter(const cli::Args& args) {
    if (args.has("--emit-tokens")) return Stage::Scan;
    if (args.has("--emit-tree")) return Stage::Parse;
    if (args.has("--emit-typed")) return Stage::TypeCheck;
    if (args.has("--emit-armcom")) return Stage::Assemble;
    if (args.has("--link")) return Stage::Link;
    if (args.has("--run")) return Stage::Run;
    return Stage::CodeGen;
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

    pipeline::Result result;
    pipeline::Options options;
    options.stopAfter = stopAfter(args);
    try {
        std::string source = cli::readAll(positional[0]);
        if (options.stopAfter >= Stage::Link) options.runtime = loadRuntime(runtimeDir(args, argv[0]));
        if (options.stopAfter == Stage::Run) {
            for (size_t i = 1; i < positional.size(); ++i) options.args.push_back(parseValue(positional[i]));
            options.arrayMode = arrayMode;
            options.input = &std::cin;
            options.output = &out;   // stream the program's output as it runs
        }
        result = pipeline::compile(source, options);
    } catch (const common::CompileError& e) {   // unreadable file, bad argument
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
    if (!result.ok()) {
        std::cerr << "ERROR: " << result.error << '\n';
        return 1;
    }

    switch (options.stopAfter) {
        case Stage::Scan:      common::writeTokens(out, result.tokens); break;
        case Stage::Parse:     common::writeTree(out, *result.tree, false); break;
        case Stage::TypeCheck: common::writeTree(out, *result.tree, true); break;
        case Stage::CodeGen:   out << result.assembly; break;
        case Stage::Assemble:  cli::writeBytes(out, arm64::toArmcom(result.object)); break;
        case Stage::Link:      cli::writeBytes(out, result.program.code); break;
        case Stage::Run: {
            const pipeline::RunResult& run = result.run;
            if (run.crashed) std::cerr << "ERROR: " << run.crashMessage << '\n';
            std::cerr << run.registerDump;
            std::cerr << (run.crashed ? "Program crashed.\n" : "Program exited normally.\n");
            return run.crashed ? 1 : 0;
        }
    }
    return 0;
}
