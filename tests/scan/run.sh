#!/bin/bash
# NCCL scanner suite: reference output from the reference scanner, a token-kind
# coverage file, and lexical error cases.
cd "$(dirname "$0")" && source ../lib.sh

# scan FILE - prints FILE's tokens ("-" reads stdin).
scan() { "$NCCL" compile --emit=tokens "$@"; }

scan "$GOLDEN/scan/bigtest.nccl" > "$TMP/bigtest.tokens"
check_text "reference scanner: bigtest.nccl" "$GOLDEN/scan/bigtest.tokens" "$TMP/bigtest.tokens"

scan kinds.nccl > "$TMP/kinds.tokens"
check_text "every token kind, keywords, munching edge cases" kinds.expected "$TMP/kinds.tokens"

printf '' | scan - > "$TMP/empty.tokens"
check_eq "empty input produces no tokens" "" "$(cat "$TMP/empty.tokens")"

for f in errors/*.nccl; do
    check_error "error: $(basename "$f" .nccl)" "$NCCL" compile --emit=tokens "$f"
done

finish
