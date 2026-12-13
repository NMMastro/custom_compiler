// smm - tokenize a string with a DFA using Simplified Maximal Munch.
//
//   smm [file.dfa]
//
// Reads a .dfa file and treats the first line after .INPUT as one string to
// tokenize (whitespace included). Prints one lexeme per line, or ERROR if the
// string cannot be tokenized.
#include <sstream>

#include "shared/dfa.h"
#include "tools/cli.h"

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);
    return cli::runTool([&](std::ostream& out) {
        std::istringstream in(cli::readAll(args.positional.empty() ? "-" : args.positional[0]));
        common::Dfa dfa = common::Dfa::parse(in);
        std::string input;
        std::getline(in, input);
        for (const common::Dfa::Lexeme& lexeme : dfa.scan(input)) out << lexeme.text << '\n';
    });
}
