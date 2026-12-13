// ncclparse - parse NCCL tokens into a parse tree.
//
//   ncclparse [tokens.txt]       reads "KIND lexeme" lines, writes a .tree file
//   ncclparse --reparse [file]   reads a .tree/.typed file and writes it back
//                                (exercises the tree reader; used by the tests)
//
// On a syntax error prints exactly "ERROR at k" (k = 1 + tokens consumed).
#include <sstream>

#include "shared/parse_tree.h"
#include "shared/token.h"
#include "stages/2_parse/slr_parser.h"
#include "tools/cli.h"

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);
    std::string source = cli::readAll(args.positional.empty() ? "-" : args.positional[0]);
    std::istringstream in(source);
    try {
        std::unique_ptr<common::Node> tree =
            args.has("--reparse") ? common::readTree(in) : nccl::parse(common::readTokens(in));
        common::writeTree(std::cout, *tree, /*withTypes=*/args.has("--reparse"));
    } catch (const common::CompileError& e) {
        // The reference contract for this tool is the bare message on stderr.
        std::cerr << e.message() << '\n';
        return 1;
    }
    return 0;
}
