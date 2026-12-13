// link - link ARMCOM object files.
//
//   link a.com b.com ...            merged ARMCOM file on stdout
//   link --strip a.com b.com ...    raw machine code on stdout; every import
//                                   must be resolved
//   link --symbols ...              also list the merged symbol table on stderr
//
// Order matters only in that code is laid out in argument order; the
// allocation library must come last because its heap begins where the program
// ends.
#include "shared/armcom.h"
#include "stages/6_link/linker.h"
#include "tools/cli.h"

int main(int argc, char** argv) {
    cli::Args args = cli::parseArgs(argc, argv);
    if (args.positional.empty()) {
        std::cerr << "usage: link [--strip] [--symbols] file.com...\n";
        return 2;
    }
    return cli::runTool([&](std::ostream& out) {
        std::vector<arm64::ObjectFile> objects;
        for (const std::string& path : args.positional) {
            std::vector<uint8_t> bytes = cli::readBytes(path);
            if (!arm64::isArmcom(bytes)) throw common::CompileError("link", "'" + path + "' is not an ARMCOM file");
            objects.push_back(arm64::fromArmcom(bytes));
        }
        arm64::ObjectFile linked = arm64::link(objects);
        if (args.has("--symbols")) {
            for (const auto& s : linked.exports) std::cerr << s.name << ' ' << s.offset << '\n';
            for (const auto& s : linked.imports) std::cerr << s.name << " (unresolved, used at " << s.offset << ")\n";
        }
        if (args.has("--strip")) {
            arm64::requireFullyLinked(linked);
            cli::writeBytes(out, linked.code);
        } else {
            cli::writeBytes(out, arm64::toArmcom(linked));
        }
    });
}
