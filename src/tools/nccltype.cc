// nccltype - type-check a NCCL parse tree.
//
//   nccltype [file.tree]      writes the annotated tree as a .typed file
#include <sstream>

#include "common/parse_tree.h"
#include "tools/cli.h"
#include "nccl/type_checker.h"

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);
    return cli::runTool([&](std::ostream& out) {
        std::istringstream in(cli::readAll(args.positional.empty() ? "-" : args.positional[0]));
        std::unique_ptr<common::Node> tree = common::readTree(in);
        nccl::typeCheck(*tree);
        common::writeTree(out, *tree, /*withTypes=*/true);
    });
}
