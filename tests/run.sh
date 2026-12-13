#!/bin/bash
# run.sh - runs every test suite (tests/*/run.sh) and summarizes.
cd "$(dirname "$0")" || exit 1
total_pass=0; total_fail=0; failed_suites=()
for suite in */run.sh; do
    dir="$(dirname "$suite")"
    echo "== $dir"
    output="$(cd "$dir" && bash run.sh 2>&1)"; status=$?
    echo "$output"
    summary="$(tail -1 <<< "$output")"
    p="$(sed -E 's/.*: ([0-9]+) passed.*/\1/' <<< "$summary")"
    f="$(sed -E 's/.*, ([0-9]+) failed.*/\1/' <<< "$summary")"
    total_pass=$((total_pass + ${p:-0})); total_fail=$((total_fail + ${f:-0}))
    [ $status -ne 0 ] && failed_suites+=("$dir")
done
echo
echo "TOTAL: $total_pass passed, $total_fail failed"
if [ ${#failed_suites[@]} -ne 0 ]; then echo "Failed suites: ${failed_suites[*]}"; exit 1; fi
