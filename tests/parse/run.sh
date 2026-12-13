#!/bin/bash
# Parser suite: reference .tree files from the reference parser, a program using
# every grammar rule (checked for rule coverage and read/write round-tripping),
# and syntax errors with exact "ERROR at k" positions.
cd "$(dirname "$0")" && source ../lib.sh

"$BIN/ncclparse" "$GOLDEN/parse/minimal.tokens" > "$TMP/minimal.tree"
check_text "reference parser: minimal program" "$GOLDEN/parse/minimal.tree" "$TMP/minimal.tree"

"$BIN/ncclscan" "$GOLDEN/parse/calls.nccl" | "$BIN/ncclparse" > "$TMP/a6.tree"
check_text "reference parser: calls.nccl (procedures, params, calls)" "$GOLDEN/parse/calls.tree" "$TMP/a6.tree"

# The println reference is typed; stripping the annotations gives the parse tree.
sed -E 's/ : long\*?$//' "$GOLDEN/type/println.typed" > "$TMP/a7.expected.tree"
"$BIN/ncclscan" "$GOLDEN/parse/println.nccl" | "$BIN/ncclparse" > "$TMP/a7.tree"
check_text "reference parser: println.nccl (via untyped .typed)" "$TMP/a7.expected.tree" "$TMP/a7.tree"

# Every grammar rule appears in the tree for allrules.nccl.
"$BIN/ncclscan" allrules.nccl | "$BIN/ncclparse" > "$TMP/all.tree"
missing=""
while IFS= read -r rule; do
    [[ -z "$rule" || "$rule" == .CFG || "$rule" == "start BOF procedures EOF" ]] && continue
    grep -qxF "$rule" "$TMP/all.tree" || missing="$missing [$rule]"
done < <(sed -n '/kNcclCfg = R"(/,/)";/p' "$ROOT/src/stages/2_parse/grammar.h" | sed '1s/.*R"(//; $d')
check_eq "allrules.nccl covers every grammar rule" "" "$missing"

# Tree reader ∘ writer is the identity (the type checker and code generator
# rebuild the tree from this text, so it must carry everything).
"$BIN/ncclparse" --reparse "$TMP/all.tree" > "$TMP/all.rt.tree"
check_text "parse tree text round trip" "$TMP/all.tree" "$TMP/all.rt.tree"

for f in errors/*.nccl; do
    name="$(basename "$f" .nccl)"
    k="$(cat "errors/$name.expected")"
    actual="$("$BIN/ncclscan" "$f" | "$BIN/ncclparse" 2>&1 >/dev/null)"
    check_eq "syntax error: $name" "ERROR at $k" "$actual"
done

finish
