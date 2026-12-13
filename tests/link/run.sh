#!/bin/bash
# Linker suite: ARMCOM writing (vs. the reference assembler), linking (vs. the reference linker),
# round-tripping the prebuilt runtime libraries, linking against them
# and running the result, error handling, and the relocating loader.
cd "$(dirname "$0")" && source ../lib.sh
RUNTIME="$ROOT/runtime"

# reg NAME - the value of a register from the dump on stderr, e.g. "x5".
reg() { grep -E "(^|\s)$1:" "$TMP/dump" | sed -E "s/.*$1:[[:space:]]+(0x[0-9a-f]+).*/\1/"; }

# run ARGS... - runs the emulator; stdout goes to $TMP/out, the dump to $TMP/dump.
run() { "$NCCL" emu "$@" > "$TMP/out" 2> "$TMP/dump"; }

# --- ARMCOM writer vs. the reference assembler -------------------------------------------
"$NCCL" asm --armcom "$GOLDEN/link/literal.asm" > "$TMP/a7.com"
check_bytes "reference armcom: literal.asm" "$GOLDEN/link/literal.com" "$TMP/a7.com"
"$NCCL" asm --armcom "$GOLDEN/link/selfpatch.asm" > "$TMP/a8.com"
check_bytes "reference armcom: selfpatch.asm" "$GOLDEN/link/selfpatch.com" "$TMP/a8.com"
"$NCCL" asm "$GOLDEN/link/print_once.asm" > "$TMP/p6.bin"
check_bytes "reference binary: print_once.asm (raw)" "$GOLDEN/link/print_once.bin" "$TMP/p6.bin"

# --- ARMCOM reader/writer round trip on the runtime libraries -------------------------
for lib in print alloc; do
    "$NCCL" link "$RUNTIME/$lib.com" > "$TMP/$lib.rt.com"
    check_bytes "armcom round trip: $lib.com" "$RUNTIME/$lib.com" "$TMP/$lib.rt.com"
done
"$NCCL" link "$GOLDEN/link/ptr_compare.com" > "$TMP/output.rt.com"
check_bytes "armcom round trip: compiler output (ptr_compare.com)" "$GOLDEN/link/ptr_compare.com" "$TMP/output.rt.com"

# --- linker vs. the reference linker ----------------------------------------------------------
"$NCCL" link --strip "$GOLDEN/link/ptr_compare.com" "$RUNTIME/print.com" > "$TMP/linked.bin"
check_bytes "reference linker: ptr_compare.com + print.com --strip" "$GOLDEN/link/ptr_compare_linked.bin" "$TMP/linked.bin"
# ptr_compare.com was compiled from a program returning 241 if the array pointer a < NULL, else 1.
run -a "$TMP/linked.bin" 1 2 3;  check_eq "linked program runs: a < NULL (unsigned) -> 241" "0xf1" "$(reg x0)"

# --- link against alloc.com and run --------------------------------------------------
"$NCCL" asm --armcom alloc_demo.asm > "$TMP/alloc_demo.com"
"$NCCL" link --strip "$TMP/alloc_demo.com" "$RUNTIME/print.com" "$RUNTIME/alloc.com" > "$TMP/alloc_demo.bin"
run "$TMP/alloc_demo.bin"
check_eq "alloc demo: new/store/load/print/delete" "24" "$(cat "$TMP/out")"
check_eq "alloc demo: return value" "0x18" "$(reg x0)"

# --- three-file link with relocation, chained imports, and associativity --------------
for f in a b c; do "$NCCL" asm --armcom "two_files_$f.asm" > "$TMP/$f.com"; done
"$NCCL" link --strip "$TMP/a.com" "$TMP/b.com" "$TMP/c.com" > "$TMP/abc.bin"
run "$TMP/abc.bin";  check_eq "three-file link: helper() + shared = 42" "0x2a" "$(reg x0)"
"$NCCL" link "$TMP/b.com" "$TMP/c.com" > "$TMP/bc.com"
"$NCCL" link --strip "$TMP/a.com" "$TMP/bc.com" > "$TMP/a_bc.bin"
check_bytes "linking is associative: a+(b+c) == a+b+c" "$TMP/abc.bin" "$TMP/a_bc.bin"
"$NCCL" link "$TMP/a.com" "$TMP/b.com" > "$TMP/ab.com"
check_eq "partial link keeps unresolved import" "shared (unresolved, used at 52)" \
    "$("$NCCL" link --symbols "$TMP/ab.com" 2>&1 >/dev/null | grep unresolved | head -1)"

# --- errors -------------------------------------------------------------------------------
"$NCCL" asm --armcom dup_export.asm > "$TMP/dup.com"
check_error "error: duplicate export across files" "$NCCL" link "$TMP/b.com" "$TMP/dup.com"
check_error "error: --strip with unresolved import" "$NCCL" link --strip "$TMP/a.com" "$TMP/b.com"
check_error "error: not an ARMCOM file" "$NCCL" link "$GOLDEN/link/print_once.bin"
printf 'ldr x1, 8\nb 12\n.8byte nowhere\n' > "$TMP/undef.asm"
check_error "error: .8byte of undeclared symbol" "$NCCL" asm --armcom "$TMP/undef.asm"

# --- the relocating loader ---------------------------------------------------------
"$NCCL" asm "$ROOT/examples/loader/load.asm" > "$TMP/load.bin"
"$NCCL" asm --armcom loader_relocate_input.asm > "$TMP/p7.com"
printf '.8byte 0x10000\n' | "$NCCL" asm > "$TMP/alpha.bin"
cat "$TMP/alpha.bin" "$TMP/p7.com" | run "$TMP/load.bin"
check_text "loader: reference transcript (relocation of changeMe visible)" loader_relocate.expected "$TMP/out"
# A second input (no relocations; program patches 0x10004 directly).
run "$TMP/load.bin" < "$GOLDEN/link/selfpatch_loader.in"
check_eq "loader: self-patching program shows 241 on the second print" \
    "$(printf '03 00 00 14 00 00 00 00 \n00 00 00 00 42 00 00 58 \n03 00 00 14 f1 00 00 00 \n00 00 00 00 43 00 00 58 \n03 00 00 14 04 00 01 00 \n00 00 00 00 62 00 00 f8 \nc0 03 1f d6 00 00 00 00 \n03 00 00 14 f1 00 00 00 \n00 00 00 00 42 00 00 58 \n03 00 00 14 f1 00 00 00 \n00 00 00 00 43 00 00 58 \n03 00 00 14 04 00 01 00 \n00 00 00 00 62 00 00 f8 \nc0 03 1f d6 00 00 00 00 ')" \
    "$(cat "$TMP/out")"

finish
