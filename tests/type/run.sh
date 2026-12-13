#!/bin/bash
# Type checker suite: the reference type checker's output, the minimal example,
# one negative program per semantic rule in the NCCL specification, and the
# positive edge cases the specification calls out.
cd "$(dirname "$0")" && source ../lib.sh
front() { "$BIN/ncclscan" "$1" | "$BIN/ncclparse" | "$BIN/nccltype"; }

front "$GOLDEN/parse/println.nccl" > "$TMP/a7.typed"
check_text "reference type checker: println.nccl" "$GOLDEN/type/println.typed" "$TMP/a7.typed"

printf 'long wain(long a, long b) { return 241; }\n' > "$TMP/spec.nccl"
front "$TMP/spec.nccl" > "$TMP/spec.typed"
check_text "minimal example annotations" minimal.typed "$TMP/spec.typed"

# Every expression node in a fully typed tree carries a type; nothing else does.
front ../parse/allrules.nccl > "$TMP/all.typed"
untyped_exprs="$(grep -E '^(expr|term|factor|lvalue|NUM|NULL) ' "$TMP/all.typed" | grep -vc ' : long')"
typed_others="$(grep -vE '^(expr|term|factor|lvalue|NUM|NULL|ID) ' "$TMP/all.typed" | grep -c ' : long')"
check_eq "allrules: every expression node typed, no others" "0 0" "$untyped_exprs $typed_others"
"$BIN/ncclparse" --reparse "$TMP/all.typed" > "$TMP/all.rt.typed"
check_text ".typed round trip" "$TMP/all.typed" "$TMP/all.rt.typed"

for f in valid/*.nccl; do
    if front "$f" > /dev/null 2> "$TMP/err"; then pass "valid: $(basename "$f" .nccl)"; else fail "valid: $(basename "$f" .nccl)" "$(cat "$TMP/err")"; fi
done
for f in errors/*.nccl; do
    "$BIN/ncclscan" "$f" | "$BIN/ncclparse" > "$TMP/in.tree" || fail "errors/$(basename "$f"): should parse" "$(cat "$TMP/in.tree")"
    check_error "semantic error: $(basename "$f" .nccl)" "$BIN/nccltype" "$TMP/in.tree"
done

finish
