// ncclscan - tokenize a NCCL program.
//
//   ncclscan [file.nccl]      one "KIND lexeme" line per token on stdout
#include "shared/token.h"
#include "stages/1_scan/lexer.h"
#include "tools/cli.h"

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);
    return cli::runTool([&](std::ostream& out) {
        std::string source = cli::readAll(args.positional.empty() ? "-" : args.positional[0]);
        common::writeTokens(out, nccl::scan(source));
    });
}
