// pipeline.h - runs the compiler's seven stages in order and keeps every
// stage's output.
//
//   1 scan        source text   → tokens               stages/1_scan
//   2 parse       tokens        → parse tree           stages/2_parse
//   3 typecheck   parse tree    → typed parse tree     stages/3_typecheck
//   4 codegen     typed tree    → ARM64 assembly text  stages/4_codegen
//   5 assemble    assembly      → object file          stages/5_assemble
//   6 link        object file + runtime → one program  stages/6_link
//   7 run         program       → output, registers    stages/7_run
//
// compile() is the one place that chains the stages together. The command-line
// driver calls it and prints the stage it was asked for; anything that wants to
// show the whole process (every intermediate, or exactly where a program
// failed) gets it all from one Result.
#pragma once

#include <cstdint>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "shared/object.h"
#include "shared/parse_tree.h"
#include "shared/token.h"

namespace pipeline {

// The stages, numbered as in the table above and the src/stages/ folders.
enum class Stage { Scan = 1, Parse, TypeCheck, CodeGen, Assemble, Link, Run };

// Lowercase name of a stage: "scan", "parse", "typecheck", "codegen",
// "assemble", "link", "run".
std::string_view stageName(Stage stage);

// What to run, and what to run it with.
struct Options {
    // The last stage to run. Later stages are skipped, so a program that fails
    // to parse can still be scanned.
    Stage stopAfter = Stage::CodeGen;

    // Runtime libraries (print.com, alloc.com) linked after the program, in
    // order. Needed from Stage::Link on; alloc.com must come last because its
    // heap starts where the program ends.
    std::vector<arm64::ObjectFile> runtime;

    // Stage::Run only. Without arrayMode the first two values go in x0 and x1;
    // with it, all of them are placed in memory as an array (x0 = address,
    // x1 = length).
    std::vector<int64_t> args;
    bool arrayMode = false;
    std::istream* input = nullptr;   // the program's stdin; nullptr means empty
    std::ostream* output = nullptr;  // the program's stdout; nullptr captures it in RunResult::output
};

// What happened when the program ran in the emulator.
struct RunResult {
    std::string output;         // the program's stdout, if Options::output was nullptr
    std::string registerDump;   // final registers, in the reference emulator's format
    uint64_t x0 = 0;            // wain's return value
    uint64_t instructionCount = 0;
    bool crashed = false;       // e.g. a NULL dereference; the program still "ran"
    std::string crashMessage;
};

// Every stage's output. A field is filled in once its stage completes; fields
// for stages after `completed` stay empty.
struct Result {
    std::vector<common::Token> tokens;    // 1 scan
    std::unique_ptr<common::Node> tree;   // 2 parse; 3 typecheck adds types in place
    std::string assembly;                 // 4 codegen
    arm64::ObjectFile object;             // 5 assemble
    arm64::ObjectFile program;            // 6 link: fully linked, runs at address 0
    RunResult run;                        // 7 run

    std::optional<Stage> completed;       // the last stage that finished
    std::optional<Stage> failedStage;     // set if a stage rejected the program
    std::string error;                    // "<stage>: <detail>", as the tools print it

    // True unless some stage rejected the program.
    bool ok() const { return !failedStage.has_value(); }
};

// Runs stages 1..options.stopAfter on `source`. Never throws for a bad
// program: a compile error stops the pipeline and is recorded in the Result.
Result compile(std::string_view source, const Options& options);

}  // namespace pipeline
