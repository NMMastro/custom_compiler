// error.h - the single error type used by every stage of the toolchain.
//
// Any stage (lexer, parser, type checker, assembler, linker, emulator...) reports
// a fatal problem by throwing CompileError. The stages never catch it
// themselves: pipeline::compile() records it in its Result, and main() prints
// it as "ERROR: <stage>: <message>" and exits 1.
#pragma once

#include <stdexcept>
#include <string>
#include <utility>

namespace common {

class CompileError : public std::runtime_error {
public:
    // what() is "<stage>: <message>", the form every error is printed in.
    CompileError(std::string stage, std::string message)
        : std::runtime_error(stage + ": " + message),
          stage_(std::move(stage)),
          message_(std::move(message)) {}

    // Which stage raised the error, e.g. "assembler" or "type checker".
    const std::string& stage() const { return stage_; }

    // The human-readable detail, without the stage prefix.
    const std::string& message() const { return message_; }

private:
    std::string stage_;
    std::string message_;
};

}  // namespace common
