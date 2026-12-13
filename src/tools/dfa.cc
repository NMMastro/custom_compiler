// dfa - run a DFA over test strings.
//
//   dfa [file.dfa]
//
// Reads a .dfa file whose .INPUT section lists whitespace-separated strings
// (".EMPTY" for the empty string) and prints "<string> true|false" for each.
#include <sstream>

#include "shared/dfa.h"
#include "tools/cli.h"

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);
    return cli::runTool([&](std::ostream& out) {
        std::istringstream in(cli::readAll(args.positional.empty() ? "-" : args.positional[0]));
        common::Dfa dfa = common::Dfa::parse(in);
        std::string word;
        while (in >> word) {
            std::string input = word == ".EMPTY" ? "" : word;
            out << word << ' ' << (dfa.accepts(input) ? "true" : "false") << '\n';
        }
    });
}
