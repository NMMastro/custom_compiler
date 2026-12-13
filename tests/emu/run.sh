#!/bin/bash
# Emulator suite. Every binary here was produced by the REFERENCE toolchain
# (its assembler or its compiler), so these checks validate the emulator
# independently of our own assembler and compiler. Expected values come from
# the reference transcripts.
cd "$(dirname "$0")" && source ../lib.sh

# reg NAME - the value of a register from the dump on stderr, e.g. "x5".
reg() { grep -E "(^|\s)$1:" "$TMP/dump" | sed -E "s/.*$1:[[:space:]]+(0x[0-9a-f]+).*/\1/"; }

# run ARGS... - runs the emulator; stdout goes to $TMP/out, the dump to $TMP/dump.
run() { "$NCCL" emu "$@" > "$TMP/out" 2> "$TMP/dump"; }

# --- machine-code programs, with register dumps from the reference transcripts ---
run "$GOLDEN/asm/br30.arm";                 check_eq "br30: returns to loader"   "0xfffffe4" "$(reg pc)"
run "$GOLDEN/asm/add.arm" 30 25;            check_eq "add 30 25 -> x5"            "0x37" "$(reg x5)"
run "$GOLDEN/asm/mult.arm" 30 25;           check_eq "mult 30 25 -> x5"           "0x2ee" "$(reg x5)"
run "$GOLDEN/asm/mult.arm" -7 6;            check_eq "mult -7 6 -> x5 (signed)"   "0xffffffffffffffd6" "$(reg x5)"
run "$GOLDEN/asm/2x-1.arm" 20;              check_eq "2x-1 20 -> x5"              "0x27" "$(reg x5)"
run "$GOLDEN/asm/self-modifying.arm" 5 4094
check_eq "self-modifying 5 4094 -> x5 = x1"    "0xffe" "$(reg x5)"
check_eq "self-modifying: x1 unchanged"        "0xffe" "$(reg x1)"
check_eq "self-modifying: rewritten instr in x3" "0xd61f03c08b3f6025" "$(reg x3)"
run "$GOLDEN/asm/self-modifying.arm" 20 7;  check_eq "self-modifying 20 7 -> x20"  "0x7" "$(reg x20)"
check_eq "initial register conventions (x29, sp)" "0x1000000 0x1000000" "$(reg x29) $(reg sp)"
check_eq "normal exit message" "Program exited normally." "$(tail -1 "$TMP/dump")"

# --- assembly programs with memory-mapped I/O and procedures --------------------
printf 'meowza!\n' | run "$GOLDEN/asm/tac.bin";  check_eq "tac reverses stdin" "$(printf '\n!azwoem')" "$(cat "$TMP/out")"
printf 'ab' | run "$GOLDEN/asm/tac.bin";          check_eq "tac, no trailing newline" "ba" "$(cat "$TMP/out")"
for v in 241 0 -1 7 -9223372036854775808 9223372036854775807 1000000; do
    run "$GOLDEN/asm/print.bin" "$v";  check_eq "print $v" "$v" "$(cat "$TMP/out")"
done
run "$GOLDEN/asm/print.bin" 241 0x1234;  check_eq "print preserves x1" "0x1234" "$(reg x1)"
# Stirling numbers of the first kind, from the reference table.
for nk in "0 0 1" "1 1 1" "3 1 2" "3 2 3" "4 2 11" "5 3 35" "6 1 120" "6 2 274" "6 3 225" "6 4 85" "6 6 1" "4 0 0"; do
    set -- $nk
    run "$GOLDEN/asm/stirling.bin" "$1" "$2"
    check_eq "stirling($1,$2) = $3" "$(printf '0x%x' "$3")" "$(reg x0)"
done
run "$GOLDEN/asm/stirling.bin" 6 3;  check_eq "stirling preserves x1" "0x3" "$(reg x1)"
# increasing.bin uses the integer compare procedure appended at assembly time.
run -a "$GOLDEN/asm/increasing.bin" 1 2 3 4;    check_eq "increasing [1,2,3,4] -> 1" "0x1" "$(reg x0)"
run -a "$GOLDEN/asm/increasing.bin" 1 3 3 4;    check_eq "increasing [1,3,3,4] -> 0" "0x0" "$(reg x0)"
run -a "$GOLDEN/asm/increasing.bin" -5 -1 0 8;  check_eq "increasing negatives -> 1" "0x1" "$(reg x0)"

# --- NCCL programs compiled by the REFERENCE compiler ----------------------------
# These exercise the runtime libraries (init/new/delete, print) end to end.
run -a "$GOLDEN/emu/practice.bin" 1 2 2 3 3 3;            check_eq "practice [1,2,2,3,3,3] -> 3" "0x3" "$(reg x0)"
run -a "$GOLDEN/emu/practice.bin" 4 4 4 2 2 2 -3 -3 -3;   check_eq "practice three-way tie -> 2" "0x2" "$(reg x0)"
run -a "$GOLDEN/emu/practice.bin" 1 -1 2 -2;              check_eq "practice tie-break -> -1" "0xffffffffffffffff" "$(reg x0)"
run -a "$GOLDEN/emu/practice.bin" 241;                    check_eq "practice single element" "0xf1" "$(reg x0)"
for case in "12345 10 12345" "342391 8 1234567" "147 2 10010011" "683248722 36 BASE36" "571408 29 NCCL" "0 10 0"; do
    set -- $case
    run "$GOLDEN/emu/radix.bin" "$1" "$2"
    check_eq "radix($1, $2) prints $3" "$3" "$(cat "$TMP/out")"
    check_eq "radix($1, $2) returns 0" "0x0" "$(reg x0)"
done
run "$GOLDEN/emu/radix.bin" -1 3;    check_eq "radix(-1, 3) -> 1, no output"  "0x1 " "$(reg x0) $(cat "$TMP/out")"
run "$GOLDEN/emu/radix.bin" 15 1;    check_eq "radix(15, 1) -> 2, no output"  "0x2 " "$(reg x0) $(cat "$TMP/out")"
run "$GOLDEN/emu/radix.bin" -37 37;  check_eq "radix(-37, 37) -> 1"           "0x1" "$(reg x0)"

# --- crashes ----------------------------------------------------------------------
"$NCCL" asm crash_null.asm > "$TMP/crash_null.bin"
check_error "crash: NULL (-65536) dereference" "$NCCL" emu --quiet "$TMP/crash_null.bin"
"$NCCL" asm crash_unaligned.asm > "$TMP/crash_unaligned.bin"
check_error "crash: unaligned load" "$NCCL" emu --quiet "$TMP/crash_unaligned.bin"
"$NCCL" asm crash_bad_instr.asm > "$TMP/crash_bad_instr.bin"
check_error "crash: executing data" "$NCCL" emu --quiet "$TMP/crash_bad_instr.bin"

# --- round trip: our assembler's output runs like the golden binaries ------------
"$NCCL" asm "$GOLDEN/asm/print.asm" > "$TMP/print2.bin"
run "$TMP/print2.bin" -241;  check_eq "round trip: asm(print.asm) prints -241" "-241" "$(cat "$TMP/out")"

finish
