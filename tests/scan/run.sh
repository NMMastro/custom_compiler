#!/bin/bash
# NCCL scanner suite: reference output from the reference scanner, a token-kind
# coverage file, and lexical error cases.
cd "$(dirname "$0")" && source ../lib.sh

"$BIN/ncclscan" "$GOLDEN/scan/bigtest.nccl" > "$TMP/bigtest.tokens"
check_text "reference scanner: bigtest.nccl" "$GOLDEN/scan/bigtest.tokens" "$TMP/bigtest.tokens"

"$BIN/ncclscan" kinds.nccl > "$TMP/kinds.tokens"
check_text "every token kind, keywords, munching edge cases" kinds.expected "$TMP/kinds.tokens"

printf '' | "$BIN/ncclscan" > "$TMP/empty.tokens"
check_eq "empty input produces no tokens" "" "$(cat "$TMP/empty.tokens")"

for f in errors/*.nccl; do
    check_error "error: $(basename "$f" .nccl)" "$BIN/ncclscan" "$f"
done

finish
