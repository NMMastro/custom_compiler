// pipeline.cc - runs the seven stages in order, handing each one's output to
// the next.
//
// See pipeline.h for the Options and Result types.
#include "pipeline.h"

#include <sstream>

#include "shared/error.h"
#include "stages/1_scan/lexer.h"
#include "stages/2_parse/slr_parser.h"
#include "stages/3_typecheck/type_checker.h"
#include "stages/4_codegen/codegen.h"
#include "stages/5_assemble/assembler.h"
#include "stages/6_link/linker.h"
#include "stages/7_run/emulator.h"

namespace pipeline {

namespace {

// Marks `stage` as completed; true if the pipeline should stop here.
bool finish(Result& result, Stage stage, const Options& options) {
    result.completed = stage;
    return stage == options.stopAfter;
}

// Stage 7. A crash is a property of the program, not a compile error, so it is
// recorded in RunResult rather than failing the pipeline.
RunResult runProgram(const arm64::ObjectFile& program, const Options& options) {
    // No input stream means empty stdin; no output stream means capture it.
    std::istringstream noInput;
    std::ostringstream capturedOutput;
    std::istream& in = options.input ? *options.input : noInput;
    std::ostream& out = options.output ? *options.output : capturedOutput;

    arm64::Emulator emulator(in, out);
    emulator.load(program.code);
    if (options.arrayMode) {
        emulator.placeArray(options.args);
    } else {
        for (size_t i = 0; i < options.args.size() && i < 2; ++i) {
            emulator.setReg(static_cast<int>(i), static_cast<uint64_t>(options.args[i]));
        }
    }

    RunResult run;
    try {
        emulator.run();
    } catch (const common::CompileError& e) {
        run.crashed = true;
        run.crashMessage = e.what();
    }
    out.flush();

    std::ostringstream registers;
    emulator.dumpRegisters(registers);
    run.registerDump = registers.str();
    run.output = capturedOutput.str();
    run.x0 = emulator.reg(0);
    run.instructionCount = emulator.instructionCount();
    return run;
}

}  // namespace

// The lowercase name used in the --emit flag and on the website.
std::string_view stageName(Stage stage) {
    switch (stage) {
        case Stage::Scan:      return "scan";
        case Stage::Parse:     return "parse";
        case Stage::TypeCheck: return "typecheck";
        case Stage::CodeGen:   return "codegen";
        case Stage::Assemble:  return "assemble";
        case Stage::Link:      return "link";
        case Stage::Run:       return "run";
    }
    return "unknown";
}

// `current` always names the stage being run, so a CompileError from any of
// them is recorded against the right stage.
Result compile(std::string_view source, const Options& options) {
    Result result;
    Stage current = Stage::Scan;

    try {
        current = Stage::Scan;
        result.tokens = nccl::scan(source);
        if (finish(result, current, options)) return result;

        current = Stage::Parse;
        result.tree = nccl::parse(result.tokens);
        if (finish(result, current, options)) return result;

        current = Stage::TypeCheck;
        nccl::typeCheck(*result.tree);
        if (finish(result, current, options)) return result;

        current = Stage::CodeGen;
        result.assembly = nccl::generate(*result.tree);
        if (finish(result, current, options)) return result;

        current = Stage::Assemble;
        result.object = arm64::assemble(result.assembly);
        if (finish(result, current, options)) return result;

        current = Stage::Link;
        std::vector<arm64::ObjectFile> objects{result.object};
        objects.insert(objects.end(), options.runtime.begin(), options.runtime.end());
        result.program = arm64::link(objects);
        arm64::requireFullyLinked(result.program);
        if (finish(result, current, options)) return result;

        current = Stage::Run;
        result.run = runProgram(result.program, options);
        finish(result, current, options);

    } catch (const common::CompileError& e) {
        result.failedStage = current;
        result.error = e.what();
    }
    return result;
}

}  // namespace pipeline
