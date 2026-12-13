#!/bin/bash
# Type checker suite: the reference type checker's output, the minimal example,
# one negative program per semantic rule in the NCCL specification, and the
# positive edge cases the specification calls out.
cd "$(dirname "$0")" && source ../lib.sh

# typed FILE - prints FILE's type-annotated parse tree.
typed() { "$NCCL" compile --emit=typed "$@"; }

typed "$GOLDEN/parse/println.nccl" > "$TMP/a7.typed"
check_text "reference type checker: println.nccl" "$GOLDEN/type/println.typed" "$TMP/a7.typed"

printf 'long wain(long a, long b) { return 241; }\n' > "$TMP/spec.nccl"
typed "$TMP/spec.nccl" > "$TMP/spec.typed"
check_text "minimal example annotations" minimal.typed "$TMP/spec.typed"

# Every expression node in a fully typed tree carries a type; nothing else does.
typed ../parse/allrules.nccl > "$TMP/all.typed"
untyped_exprs="$(grep -E '^(expr|term|factor|lvalue|NUM|NULL) ' "$TMP/all.typed" | grep -vc ' : long')"
typed_others="$(grep -vE '^(expr|term|factor|lvalue|NUM|NULL|ID) ' "$TMP/all.typed" | grep -c ' : long')"
check_eq "allrules: every expression node typed, no others" "0 0" "$untyped_exprs $typed_others"

# Type checking only adds annotations: removing them gives back the parse tree.
"$NCCL" compile --emit=tree ../parse/allrules.nccl > "$TMP/all.tree"
sed -E 's/ : long\*?$//' "$TMP/all.typed" > "$TMP/all.stripped"
check_text "typed tree minus types == parse tree" "$TMP/all.tree" "$TMP/all.stripped"

for f in valid/*.nccl; do
    if typed "$f" > /dev/null 2> "$TMP/err"; then pass "valid: $(basename "$f" .nccl)"; else fail "valid: $(basename "$f" .nccl)" "$(cat "$TMP/err")"; fi
done
for f in errors/*.nccl; do
    "$NCCL" compile --emit=tree "$f" > /dev/null 2> "$TMP/err" || fail "errors/$(basename "$f"): should parse" "$(cat "$TMP/err")"
    check_error "semantic error: $(basename "$f" .nccl)" "$NCCL" compile --emit=typed "$f"
done

finish
