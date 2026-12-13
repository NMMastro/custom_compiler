#!/bin/bash
# Parser suite: reference .tree files from the reference parser, a program using
# every grammar rule (checked for rule coverage), and syntax errors at exact
# token positions.
cd "$(dirname "$0")" && source ../lib.sh

# parse FILE - prints FILE's parse tree.
parse() { "$NCCL" compile --emit=tree "$@"; }

# The minimal reference is a token stream; joining its lexemes gives source
# that scans back to exactly those tokens.
awk '{ printf "%s ", $2 }' "$GOLDEN/parse/minimal.tokens" > "$TMP/minimal.nccl"
parse "$TMP/minimal.nccl" > "$TMP/minimal.tree"
check_text "reference parser: minimal program" "$GOLDEN/parse/minimal.tree" "$TMP/minimal.tree"

parse "$GOLDEN/parse/calls.nccl" > "$TMP/a6.tree"
check_text "reference parser: calls.nccl (procedures, params, calls)" "$GOLDEN/parse/calls.tree" "$TMP/a6.tree"

# The println reference is typed; stripping the annotations gives the parse tree.
sed -E 's/ : long\*?$//' "$GOLDEN/type/println.typed" > "$TMP/a7.expected.tree"
parse "$GOLDEN/parse/println.nccl" > "$TMP/a7.tree"
check_text "reference parser: println.nccl (via untyped .typed)" "$TMP/a7.expected.tree" "$TMP/a7.tree"

# Every grammar rule appears in the tree for allrules.nccl.
parse allrules.nccl > "$TMP/all.tree"
missing=""
while IFS= read -r rule; do
    [[ -z "$rule" || "$rule" == .CFG || "$rule" == "start BOF procedures EOF" ]] && continue
    grep -qxF "$rule" "$TMP/all.tree" || missing="$missing [$rule]"
done < <(sed -n '/kNcclCfg = R"(/,/)";/p' "$ROOT/src/stages/2_parse/grammar.h" | sed '1s/.*R"(//; $d')
check_eq "allrules.nccl covers every grammar rule" "" "$missing"

for f in errors/*.nccl; do
    name="$(basename "$f" .nccl)"
    k="$(cat "errors/$name.expected")"
    actual="$(parse "$f" 2>&1 >/dev/null)"
    check_eq "syntax error: $name" "ERROR: parser: syntax error at token $k" "$actual"
done

finish
