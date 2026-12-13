#!/bin/bash
# End-to-end suite: NCCL source → nccl compile (all stages, linked with the
# runtime) → nccl emu.
#
# Each case directory holds prog.nccl, args (emulator arguments, "-a" for
# array mode), optional stdin, expected stdout, and either retval (expected
# x0, decimal) or an empty `crash` marker. Also: a differential test against
# binaries produced by the reference compiler, and consistency checks
# between the full pipeline and the standalone back-end commands.
cd "$(dirname "$0")" && source ../lib.sh

# reg NAME - the value of a register from the dump on stderr, e.g. "x5".
reg() { grep -E "(^|\s)$1:" "$TMP/dump" | sed -E "s/.*$1:[[:space:]]+(0x[0-9a-f]+).*/\1/"; }

# run ARGS... - runs the emulator; stdout goes to $TMP/out, the dump to $TMP/dump.
run() { "$NCCL" emu "$@" > "$TMP/out" 2> "$TMP/dump"; }

# hex N - a decimal (possibly negative) number in the dump's hex form.
hex() { printf '0x%x' "$1"; }

for dir in cases/*/; do
    name="$(basename "$dir")"
    if ! "$NCCL" compile "$dir/prog.nccl" > "$TMP/$name.bin" 2> "$TMP/err"; then
        fail "$name: compile" "$(cat "$TMP/err")"; continue
    fi
    args=($(cat "$dir/args"))
    cmd=("$TMP/$name.bin" "${args[@]}")
    [ "${args[0]}" == "-a" ] && cmd=(-a "$TMP/$name.bin" "${args[@]:1}")
    if [ -f "$dir/stdin" ]; then run "${cmd[@]}" < "$dir/stdin"; else run "${cmd[@]}" < /dev/null; fi
    status=$?
    if [ -f "$dir/crash" ]; then
        if [ $status -ne 0 ] && grep -q '^ERROR' "$TMP/dump"; then pass "$name (crashes as required)"; else fail "$name: expected a crash" "$(cat "$TMP/dump")"; fi
        continue
    fi
    expected="$(hex "$(cat "$dir/retval")")"
    actual="$(reg x0)"
    if [ $status -eq 0 ] && [ "$expected" == "$actual" ] && cmp -s "$dir/stdout" "$TMP/out"; then
        pass "$name"
    else
        fail "$name" "status=$status x0: expected $expected got $actual"$'\n'"stdout diff:"$'\n'"$(diff "$dir/stdout" "$TMP/out" | head -5)"
    fi
done

# --- differential: our compiler vs. the reference compiler ---------------------
"$NCCL" compile "$ROOT/examples/nccl/practice.nccl" > "$TMP/practice.bin"
for a in "1 2 2 3 3 3" "4 4 4 2 2 2 -3 -3 -3" "1 -1 2 -2" "241" "-241 -241 5 5 5 -241"; do
    run -a "$TMP/practice.bin" $a; ours="$(reg x0)"
    run -a "$GOLDEN/emu/practice.bin" $a; ref="$(reg x0)"
    check_eq "differential: practice.nccl [$a]" "$ref" "$ours"
done
"$NCCL" compile "$ROOT/examples/nccl/radix.nccl" > "$TMP/radix.bin"
for a in "12345 10" "342391 8" "147 2" "683248722 36" "571408 29" "0 7" "-1 3" "15 1" "-37 37" "9223372036854775807 2"; do
    run "$TMP/radix.bin" $a; ours="$(reg x0) $(cat "$TMP/out")"
    run "$GOLDEN/emu/radix.bin" $a; ref="$(reg x0) $(cat "$TMP/out")"
    check_eq "differential: radix.nccl ($a)" "$ref" "$ours"
done

# --- the pipeline agrees with the standalone back-end commands -------------------
src="$ROOT/tests/parse/allrules.nccl"
"$NCCL" compile --emit=asm "$src" > "$TMP/g1"
"$NCCL" asm --armcom "$TMP/g1" > "$TMP/o1"; "$NCCL" compile --emit=armcom "$src" > "$TMP/o2"
check_bytes "compile --emit=armcom == asm --armcom of the generated assembly" "$TMP/o1" "$TMP/o2"
"$NCCL" link --strip "$TMP/o1" "$ROOT/runtime/print.com" "$ROOT/runtime/alloc.com" > "$TMP/l1"
"$NCCL" compile "$src" > "$TMP/l2"
check_bytes "compile == link --strip of the object file and runtime" "$TMP/l1" "$TMP/l2"
"$NCCL" compile -o "$TMP/l3" "$src"
check_bytes "compile -o FILE writes the same binary" "$TMP/l2" "$TMP/l3"
"$NCCL" run "$ROOT/tests/e2e/cases/println_sum/prog.nccl" 20 22 > "$TMP/r1" 2> "$TMP/dump"
check_eq "nccl run prints and returns" "42 0x0" "$(cat "$TMP/r1" | tr -d '\n') $(reg x0)"

# --- compile-time errors surface through the pipeline --------------------------------
printf 'long wain(long a, long b) { return c; }\n' > "$TMP/bad.nccl"
check_error "compile reports semantic errors" "$NCCL" compile "$TMP/bad.nccl"
printf 'long wain(long a, long b) { return a }\n' > "$TMP/bad2.nccl"
check_error "compile reports syntax errors" "$NCCL" compile --emit=asm "$TMP/bad2.nccl"
check_error "run reports compile errors" "$NCCL" run "$TMP/bad.nccl"

finish
