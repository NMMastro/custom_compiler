#!/bin/bash
# End-to-end suite: NCCL source → ncclc → link with the runtime → emulator.
#
# Each case directory holds prog.nccl, args (emulator arguments, "-a" for
# array mode), optional stdin, expected stdout, and either retval (expected
# x0, decimal) or an empty `crash` marker. Also: a differential test against
# binaries produced by the reference compiler, and consistency checks
# between the driver and the standalone tools.
cd "$(dirname "$0")" && source ../lib.sh
reg() { grep -E "(^|\s)$1:" "$TMP/dump" | sed -E "s/.*$1:[[:space:]]+(0x[0-9a-f]+).*/\1/"; }
run() { "$BIN/emu" "$@" > "$TMP/out" 2> "$TMP/dump"; }
hex() { printf '0x%x' "$1"; }   # decimal (possibly negative) → the dump's hex form

for dir in cases/*/; do
    name="$(basename "$dir")"
    if ! "$BIN/ncclc" --link "$dir/prog.nccl" > "$TMP/$name.bin" 2> "$TMP/err"; then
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
"$BIN/ncclc" --link "$ROOT/examples/nccl/practice.nccl" > "$TMP/practice.bin"
for a in "1 2 2 3 3 3" "4 4 4 2 2 2 -3 -3 -3" "1 -1 2 -2" "241" "-241 -241 5 5 5 -241"; do
    run -a "$TMP/practice.bin" $a; ours="$(reg x0)"
    run -a "$GOLDEN/emu/practice.bin" $a; ref="$(reg x0)"
    check_eq "differential: practice.nccl [$a]" "$ref" "$ours"
done
"$BIN/ncclc" --link "$ROOT/examples/nccl/radix.nccl" > "$TMP/radix.bin"
for a in "12345 10" "342391 8" "147 2" "683248722 36" "571408 29" "0 7" "-1 3" "15 1" "-37 37" "9223372036854775807 2"; do
    run "$TMP/radix.bin" $a; ours="$(reg x0) $(cat "$TMP/out")"
    run "$GOLDEN/emu/radix.bin" $a; ref="$(reg x0) $(cat "$TMP/out")"
    check_eq "differential: radix.nccl ($a)" "$ref" "$ours"
done

# --- driver vs. standalone tools --------------------------------------------------
src="$ROOT/tests/parse/allrules.nccl"
"$BIN/ncclscan" "$src" > "$TMP/t1"; "$BIN/ncclc" --emit-tokens "$src" > "$TMP/t2"
check_text "ncclc --emit-tokens == ncclscan" "$TMP/t1" "$TMP/t2"
"$BIN/ncclparse" "$TMP/t1" > "$TMP/p1"; "$BIN/ncclc" --emit-tree "$src" > "$TMP/p2"
check_text "ncclc --emit-tree == ncclparse" "$TMP/p1" "$TMP/p2"
"$BIN/nccltype" "$TMP/p1" > "$TMP/y1"; "$BIN/ncclc" --emit-typed "$src" > "$TMP/y2"
check_text "ncclc --emit-typed == nccltype" "$TMP/y1" "$TMP/y2"
"$BIN/ncclgen" "$TMP/y1" > "$TMP/g1"; "$BIN/ncclc" "$src" > "$TMP/g2"
check_text "ncclc (assembly) == ncclgen" "$TMP/g1" "$TMP/g2"
"$BIN/asm" --armcom "$TMP/g1" > "$TMP/o1"; "$BIN/ncclc" --emit-armcom "$src" > "$TMP/o2"
check_bytes "ncclc --emit-armcom == asm --armcom" "$TMP/o1" "$TMP/o2"
"$BIN/link" --strip "$TMP/o1" "$ROOT/runtime/print.com" "$ROOT/runtime/alloc.com" > "$TMP/l1"
"$BIN/ncclc" --link "$src" > "$TMP/l2"
check_bytes "ncclc --link == link --strip" "$TMP/l1" "$TMP/l2"
"$BIN/ncclc" --run "$ROOT/tests/e2e/cases/println_sum/prog.nccl" 20 22 > "$TMP/r1" 2> "$TMP/dump"
check_eq "ncclc --run prints and returns" "42 0x0" "$(cat "$TMP/r1" | tr -d '\n') $(reg x0)"

# --- compile-time errors surface through the driver ----------------------------------
printf 'long wain(long a, long b) { return c; }\n' > "$TMP/bad.nccl"
check_error "ncclc reports semantic errors" "$BIN/ncclc" --link "$TMP/bad.nccl"
printf 'long wain(long a, long b) { return a }\n' > "$TMP/bad2.nccl"
check_error "ncclc reports syntax errors" "$BIN/ncclc" "$TMP/bad2.nccl"

finish
