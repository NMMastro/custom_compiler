// ncclgen - generate ARM64 assembly from a typed NCCL parse tree.
//
//   ncclgen [file.typed]      assembly text on stdout (link with print.com
//                              and alloc.com to run)
#include <sstream>

#include "shared/parse_tree.h"
#include "stages/4_codegen/codegen.h"
#include "tools/cli.h"

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);
    return cli::runTool([&](std::ostream& out) {
        std::istringstream in(cli::readAll(args.positional.empty() ? "-" : args.positional[0]));
        std::unique_ptr<common::Node> tree = common::readTree(in);
        out << nccl::generate(*tree);
    });
}
