// cli.h - small helpers shared by the command-line tools.
//
// Every tool follows the same contract: read from a file argument or stdin,
// write results to stdout, and on failure print "ERROR: ..." to stderr, print
// nothing more to stdout, and exit 1. runTool() implements that contract
// around a body function so the tools themselves stay a few lines long.
#pragma once

#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "shared/error.h"

namespace cli {

// Everything after argv[0], split into flags ("--x") and positional arguments.
struct Args {
    std::vector<std::string> flags;
    std::vector<std::string> positional;

    bool has(const std::string& flag) const {
        for (const std::string& f : flags) if (f == flag) return true;
        return false;
    }
};

inline Args parseArgs(int argc, char** argv) {
    Args args;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        (arg.rfind("--", 0) == 0 ? args.flags : args.positional).push_back(arg);
    }
    return args;
}

// Reads a whole file, or stdin when path is "-" or empty.
inline std::string readAll(const std::string& path) {
    if (path.empty() || path == "-") {
        return std::string(std::istreambuf_iterator<char>(std::cin), {});
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) throw common::CompileError("cli", "cannot open '" + path + "'");
    return std::string(std::istreambuf_iterator<char>(file), {});
}

inline std::vector<uint8_t> readBytes(const std::string& path) {
    std::string text = readAll(path);
    return std::vector<uint8_t>(text.begin(), text.end());
}

inline void writeBytes(std::ostream& out, const std::vector<uint8_t>& bytes) {
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// Runs `body`, translating CompileError into the standard error contract.
// Output is buffered so that a failure part-way through leaves stdout empty.
inline int runTool(const std::function<void(std::ostream& out)>& body) {
    std::ostringstream buffer;
    try {
        body(buffer);
    } catch (const common::CompileError& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
    std::cout << buffer.str();
    return 0;
}

}  // namespace cli
