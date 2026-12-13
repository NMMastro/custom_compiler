// asm - assemble ARM64 assembly into machine code.
//
//   asm [file.asm]              raw machine code on stdout
//   asm --armcom [file.asm]     ARMCOM object file on stdout
//   asm --tokens [file.asm]     just print the token stream
//   asm --symbols [file.asm]    also print the label table on stderr
#include "shared/armcom.h"
#include "shared/token.h"
#include "stages/5_assemble/asm_lexer.h"
#include "stages/5_assemble/assembler.h"
#include "tools/cli.h"

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);
    return cli::runTool([&](std::ostream& out) {
        std::string source = cli::readAll(args.positional.empty() ? "-" : args.positional[0]);
        std::vector<common::Token> tokens = arm64::tokenizeAssembly(source);
        if (args.has("--tokens")) {
            common::writeTokens(out, tokens);
            return;
        }

        arm64::SymbolTable symbols;
        arm64::ObjectFile object = arm64::assemble(tokens, &symbols);
        if (args.has("--symbols")) {
            for (const auto& [name, address] : symbols) std::cerr << name << ' ' << address << '\n';
        }
        cli::writeBytes(out, args.has("--armcom") ? arm64::toArmcom(object) : object.code);
    });
}
