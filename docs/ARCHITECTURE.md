# Architecture

`nccl` is a complete toolchain that compiles **NCCL** (a C-like language with
`long`/`long*`, procedures, `new`/`delete`, and character I/O) into runnable
**ARM64** machine code. It includes every layer of the classic pipeline:

```
source.nccl ─scan─▶ tokens ─parse─▶ parse tree ─typecheck─▶ typed tree ─codegen─▶ prog.asm ─┐
                                                                                            │
  ┌─────────────────────────────────────────────────────────────────────────────────────────┘
  │
  └─assemble─▶ prog.com ────────┐
              runtime/print.com ┼─link─▶ prog.bin ─run─▶ stdout, x0
              runtime/alloc.com ┘
```

Every arrow is a documented text or binary format, so each stage's output can
be inspected and tested on its own. The source tree mirrors the pipeline: each
stage has a numbered folder, `src/stages/1_scan` through `src/stages/7_run`.

`pipeline::compile()` (`src/pipeline.{h,cc}`) is the one place that chains the
stages. It runs them in memory (no re-parsing between stages) up to a chosen
stop point and returns a `Result` holding *every* stage's output - tokens, tree,
typed tree, assembly, object file, linked program, run output - or the stage
that rejected the program and why.

There is one executable, `nccl` (`src/main.cc`):

| Command | What it does |
|---|---|
| `nccl compile prog.nccl [-o FILE]` | All stages through linking; raw machine code out |
| `nccl compile --emit=tokens\|tree\|typed\|asm\|armcom prog.nccl` | Stop after stage 1, 2, 3, 4 or 5 and print its output |
| `nccl run prog.nccl [-a] [values…]` | All seven stages: compile, link, and run in the emulator |
| `nccl asm`, `nccl link`, `nccl emu` | Stages 5, 6 and 7 on their own, for hand-written assembly, object files and binaries |
| `nccl disasm` | Machine code or an ARMCOM file back to assembly |

## Design principles

1. **Library + one thin program.** All logic lives in the stage folders and
   `shared/` (C++ namespaces `nccl::` for the language stages 1-4, `arm64::` for
   the machine stages 5-7). `main.cc` only turns command-line arguments into
   calls to `pipeline::compile()` or a single stage, and prints the result.
2. **One source of truth for the ISA.** `shared/isa` holds the instruction table
   (mnemonic, opcode bits, operand kinds). The assembler encodes with it and the
   emulator decodes with it, so an encoding bug cannot hide in one without
   showing up in the other.
3. **Stages communicate through documented formats** - token lines, `.tree`,
   `.typed`, ARM64 assembly text, ARMCOM object files, raw machine code.
4. **Errors are exceptions.** `CompileError{stage, message}` propagates to the
   tool's `main()`, which prints `ERROR: <stage>: <message>` to stderr and
   exits 1. No sentinel return values.
5. **No manual memory management.** Parse trees use `std::unique_ptr`; there is
   no `new`/`delete` outside the NCCL programs being compiled.
6. **Generated assembly is self-describing.** The code generator emits
   `// comments` naming the source construct, so `prog.asm` reads like a
   worked example rather than a dump.

## Repository layout

```
custom_compiler/
├── README.md                   overview · quickstart · demo transcript
├── Makefile                    builds bin/nccl; `make test`; `make examples`
├── docs/
│   ├── ARCHITECTURE.md         this file
│   ├── BUILD_PLAN.md           implementation order with test gates
│   ├── NCCL.md                 language reference: tokens, grammar, type rules
│   ├── ARM64.md                instruction subset, encodings, I/O, emulator conventions
│   ├── ARMCOM.md               object-file format and the linking algorithm
│   └── CODEGEN.md              calling convention, frame layout, register map
├── src/
│   ├── pipeline.{h,cc}         compile(): runs stages 1→7, keeps every stage's output
│   ├── stages/                 one folder per compiler stage, in pipeline order
│   │   ├── 1_scan/
│   │   │   ├── lexer.{h,cc}        scan(): SMM + keyword promotion + NUM range check
│   │   │   └── nccl_dfa.h          scanner DFA as a raw-string literal
│   │   ├── 2_parse/
│   │   │   ├── slr_parser.{h,cc}   generic SLR(1) driver → parse tree
│   │   │   └── grammar.h           CFG + SLR(1) transition/reduction tables (raw strings)
│   │   ├── 3_typecheck/
│   │   │   └── type_checker.{h,cc} symbol tables, signatures, type rules; annotates tree
│   │   ├── 4_codegen/
│   │   │   └── codegen.{h,cc}      typed tree → ARM64 assembly text (Emitter helper)
│   │   ├── 5_assemble/
│   │   │   ├── assembler.{h,cc}    two-pass assembler → ObjectFile
│   │   │   ├── asm_lexer.{h,cc}    assembly tokenizer (emits NEWLINE tokens)
│   │   │   └── asm_dfa.h           assembly-language scanner DFA (raw string)
│   │   ├── 6_link/
│   │   │   └── linker.{h,cc}       merge ObjectFiles: relocate, resolve, check
│   │   └── 7_run/
│   │       └── emulator.{h,cc}     registers, memory, memory-mapped I/O, run loop
│   ├── shared/                 used by more than one stage
│   │   ├── error.h             CompileError                                    (all)
│   │   ├── token.{h,cc}        Token{kind, lexeme}; "KIND lexeme" line I/O       (1, 2, 5)
│   │   ├── dfa.{h,cc}          DFA loaded from the .dfa text format; SMM loop    (1, 5)
│   │   ├── parse_tree.{h,cc}   Node{rule|token, children, type}; .tree/.typed    (2, 3, 4)
│   │   ├── isa.{h,cc}          ARM64 instruction table; encode() / decode()      (5, 7)
│   │   ├── object.h            ObjectFile{code, relocations, imports, exports}   (5, 6)
│   │   └── armcom.{h,cc}       ObjectFile ⇄ ARMCOM bytes; strip()                (5, 6)
│   └── main.cc                 the `nccl` command: compile, run, asm, link, emu, disasm
├── runtime/                    print.com, alloc.com (prebuilt runtime libraries)
├── examples/
│   ├── nccl/                   showcase NCCL programs
│   ├── asm/                    hand-written ARM64: tac, increasing (+compare), stirling
│   └── loader/                 relocating ARMCOM loader + demo script
├── tests/
│   ├── run.sh                  `make test` entry point; runs every suite below
│   ├── lib.sh                  assertion helpers shared by the suites
│   ├── golden/                 reference outputs (see README "Origins")
│   ├── asm/ emu/ link/         back-end suites
│   ├── scan/ parse/ type/      front-end suites
│   └── e2e/cases/              NCCL programs with expected stdout / return value
└── cs241-assignment solutions/ the original coursework this was refactored from
```

## Module responsibilities

### The stages (`src/stages/`)

| Stage | Unit | Input → Output | Notes |
|---|---|---|---|
| 1 scan | `lexer` | source text → `vector<Token>` | SMM over `nccl_dfa.h`; skips whitespace and `//` comments; promotes keyword IDs (`wain`, `long`, …); rejects NUMs outside 64-bit signed range. |
| 2 parse | `slr_parser` | tokens → parse tree | Table-driven SLR(1). Tables in `grammar.h` are the SLR(1) automaton generated from the NCCL grammar. On failure throws `syntax error at token k` (k = 1 + tokens consumed). Generic over any `.CFG/.TRANSITIONS/.REDUCTIONS` triple. |
| 3 typecheck | `type_checker` | parse tree → annotated in place | One symbol table per procedure (`name → type`), a global procedure table (`name → signature`). Implements every semantic rule in `NCCL.md`; each violation throws with the rule that failed. |
| 4 codegen | `codegen` | typed tree → assembly text | Stack-machine style: every expression leaves its value in `x0`; binary operators push the left operand. Emits `.import print init new delete`. See `CODEGEN.md` for the frame layout and register map. |
| 5 assemble | `asm_lexer` | assembly text → tokens | SMM tokenizer for assembly (`ID REG ZREG INT HEXINT DOTID LABEL COMMA LBRACK RBRACK NEWLINE`). |
| 5 assemble | `assembler` | tokens → `ObjectFile` | Pass 1 groups tokens into lines and builds the symbol table (labels → byte offsets). Pass 2 encodes each instruction, resolving labels: `b`/`b.cond`/`ldr` become PC-relative offsets; `.8byte label` becomes an absolute address **plus a REL entry**; `.import id` declares an external symbol (uses become ESR entries); `.export id` publishes a label (ESD entry). |
| 6 link | `linker` | `ObjectFile`s → one `ObjectFile` | Concatenates code segments, shifts each file's RELs and ESDs by its placement offset, patches every ESR from the merged ESD table, and reports duplicate or unresolved symbols. The output can be linked again or stripped, so linking is associative. |
| 7 run | `emulator` | machine code → stdout, registers | 31 general registers + `sp`, NZCV flags, a flat byte-addressed memory. Loads a program at address 0, seeds `x0`/`x1` (or an array via `-a`), sets `sp` and a sentinel return address in `x30`, and runs the fetch–decode–execute loop until control returns to the sentinel. Loads from `0xc000000000010000` read stdin; stores to `0xc000000000010008` write stdout. Prints the same register dump as the reference emulator. |

### Shared code (`src/shared/`)

| Unit | Used by | Responsibility |
|---|---|---|
| `error.h` | every stage | `CompileError` (stage name + message). Thrown by every stage; caught by `pipeline::compile()` or `main()`. |
| `token` | 1, 2, 5 | `Token{kind, lexeme}` plus readers/writers for the one-token-per-line format shared by the NCCL scanner, the assembly tokenizer, and the parser. |
| `dfa` | 1, 5 | A deterministic finite automaton parsed from a small `.dfa` text format (`.ALPHABET / .STATES / .TRANSITIONS`). Provides `accepts()` and `munch()` - the Simplified Maximal Munch step used by both lexers. |
| `parse_tree` | 2, 3, 4 | `Node` with an owning `children` vector. A node is either a *rule* (`lhs rhs...`) or a *token* (`KIND lexeme`), optionally annotated with a type. Reads/writes the preorder `.tree` / `.typed` formats. |
| `isa` | 5, 7 | The instruction table: for each mnemonic, its fixed opcode bits, operand pattern (`d,n,m` registers / immediates and their widths), and rules such as "`xzr` only in the `m` slot, `sp` only in `d`/`n`". `encode(Instr) → uint32_t`, `decode(uint32_t) → Instr`. Also the ten `b.cond` condition codes. |
| `object.h` | 5, 6 | `ObjectFile{code, relocations, imports, exports}`: what the assembler produces and the linker consumes. |
| `armcom` | 5, 6 | Serializes an `ObjectFile` to the ARMCOM container (20-byte header, code, footer of REL/ESR/ESD records) and back. `strip()` drops the container to leave raw machine code. |

## Data formats

| Format | Produced by | Read by | Description |
|---|---|---|---|
| Token lines | 1 scan (`--emit=tokens`); `nccl asm --tokens` | - | `KIND lexeme\n` per token. |
| `.tree` | 2 parse (`--emit=tree`) | - | Preorder traversal of the parse tree; rule nodes print `lhs rhs…`, leaves print `KIND lexeme`. |
| `.typed` | 3 typecheck (`--emit=typed`) | - | `.tree` with ` : long` / ` : long*` appended to expression nodes. |
| ARM64 assembly | 4 codegen (`--emit=asm`) | `nccl asm` | Text; instruction subset in `ARM64.md`; directives `.8byte`, `.import`, `.export`. |
| ARMCOM | 5 assemble (`--emit=armcom`, `nccl asm --armcom`); `nccl link` | `nccl link`, `nccl disasm --armcom`, the loader | Object container; see `ARMCOM.md`. |
| Raw binary | 6 link (`nccl compile`, `nccl link --strip`); `nccl asm` | `nccl emu`, `nccl disasm` | Little-endian machine code, entry at byte 0. |

Inside `pipeline::compile()` the stages hand each other in-memory values, not
text; the text formats are how each stage's output is shown and tested.

## Error handling contract

Every command exits 0 with the documented output on success, or prints a line
`ERROR: <stage>: <detail>` to stderr, prints nothing to stdout, and exits 1
(output is buffered so a failure part-way through leaves stdout empty). A
program that crashes while running is reported the same way, and the emulator
also prints the register dump so the crash can be diagnosed. Bad usage prints
the usage summary and exits 2.

## Testing philosophy

A reference implementation of this toolchain exists but is not part of the
repository; its *outputs* on many inputs are, checked into `tests/golden/`.
Each stage is validated against those references before the next stage is
built (see `BUILD_PLAN.md`). The emulator is validated by running binaries
produced by the *reference* compiler; the compiler is then validated by
running its own output on the now-trusted emulator. That closes the loop
with no external dependencies.
