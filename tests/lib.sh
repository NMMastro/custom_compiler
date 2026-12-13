#!/bin/bash
# lib.sh - assertion helpers shared by every test suite.
#
# A suite is a directory under tests/ containing a run.sh that sources this
# file, calls the helpers below, and finishes with `finish`. Each helper prints
# one line per check and keeps a running pass/fail count; `finish` prints the
# suite summary and exits non-zero if anything failed.
#
# Paths: $ROOT is the repository root, $NCCL the `nccl` command, $GOLDEN the
# directory of reference outputs produced by the reference toolchain.

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
NCCL="$ROOT/bin/nccl"
GOLDEN="$ROOT/tests/golden"
SUITE="$(basename "$(pwd)")"
PASS=0
FAIL=0
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# pass NAME - records a passing check.
pass() { PASS=$((PASS + 1)); echo "  ok   $1"; }

# fail NAME [DETAIL] - records a failing check, with DETAIL indented below it.
fail() { FAIL=$((FAIL + 1)); echo "  FAIL $1"; [ -n "$2" ] && sed 's/^/       /' <<< "$2"; }

# check_bytes NAME EXPECTED_FILE ACTUAL_FILE - byte-for-byte comparison.
check_bytes() {
    if cmp -s "$2" "$3"; then pass "$1"; else
        fail "$1" "$(cmp "$2" "$3" 2>&1 | head -1; echo "expected $(wc -c < "$2") bytes, got $(wc -c < "$3")")"
    fi
}

# check_text NAME EXPECTED_FILE ACTUAL_FILE - text comparison ignoring trailing
# whitespace and blank-line differences (diff -b, so trailing whitespace is ignored).
check_text() {
    local d
    if d="$(diff -b "$2" "$3")"; then pass "$1"; else fail "$1" "$(head -20 <<< "$d")"; fi
}

# check_eq NAME EXPECTED_STRING ACTUAL_STRING
check_eq() {
    if [ "$2" == "$3" ]; then pass "$1"; else fail "$1" "expected: $2"$'\n'"actual:   $3"; fi
}

# check_error NAME CMD... - the command must exit non-zero, print a line
# starting with ERROR on stderr, and print nothing on stdout.
check_error() {
    local name="$1"; shift
    local out err status
    out="$("$@" 2>"$TMP/err")"; status=$?
    err="$(cat "$TMP/err")"
    if [ $status -ne 0 ] && [[ "$err" == ERROR* ]] && [ -z "$out" ]; then
        pass "$name  ($(head -1 <<< "$err"))"
    else
        fail "$name" "status=$status stdout='$out' stderr='$err'"
    fi
}

# finish - prints the suite summary; the exit status is 0 only if nothing failed.
finish() {
    echo "  $SUITE: $PASS passed, $FAIL failed"
    [ $FAIL -eq 0 ]
}
