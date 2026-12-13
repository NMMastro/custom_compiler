#!/bin/bash
# run.sh - compiles and runs every example, printing a short transcript.
# Invoked by `make examples`.
cd "$(dirname "$0")/.." || exit 1
NCCL=bin/nccl
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT

# banner TITLE - a section heading in the transcript.
banner() { echo; echo "### $*"; }

# show DESCRIPTION CMD... - prints the command, runs it, and prints the x0 it
# returned (read from the register dump on stderr).
show() {
    local desc="$1"; shift
    echo; echo "\$ $*    # $desc"
    "$@" 2> "$tmp/dump"
    echo "→ returned $(grep -E '^x0:' "$tmp/dump" | awk '{print $2}')"
}

banner "NCCL programs (nccl run)"
show "most frequent element, ties broken by |value| then sign" $NCCL run examples/nccl/practice.nccl -a 4 4 4 2 2 2 -3 -3 -3
show "print 9172063 in base 29"                       $NCCL run examples/nccl/radix.nccl 9172063 29
show "primes up to 50 (sieve on the heap)"           $NCCL run examples/nccl/sieve.nccl 50
show "insertion sort of the input array"             $NCCL run examples/nccl/sort.nccl -a 5 3 9 1 7
show "Collatz sequence of 6 (recursion)"             $NCCL run examples/nccl/collatz.nccl 6
echo; echo "\$ echo 'hello, world' | $NCCL run examples/nccl/reverse.nccl    # reverse stdin via a growing heap buffer"
echo 'hello, world' | $NCCL run examples/nccl/reverse.nccl 2> /dev/null; echo

banner "Hand-written ARM64 assembly (nccl asm, nccl emu)"
echo; echo "\$ echo 'meowza!' | $NCCL emu <($NCCL asm examples/asm/tac.asm)    # reverse stdin"
$NCCL asm examples/asm/tac.asm > "$tmp/tac.bin"; echo 'meowza!' | $NCCL emu --quiet "$tmp/tac.bin"; echo
echo; echo "\$ $NCCL emu <($NCCL asm examples/asm/stirling.asm) 6 3    # unsigned Stirling number f(6,3) in x0"
$NCCL asm examples/asm/stirling.asm > "$tmp/st.bin"; $NCCL emu "$tmp/st.bin" 6 3 2>&1 | grep -E '^x0:' | awk '{print "→ x0 =", $2, "(225)"}'

banner "Relocating loader (examples/loader)"
echo; echo "\$ examples/loader/demo.sh    # loads an ARMCOM file at 0x10000, relocates it, runs it, prints it twice"
bash examples/loader/demo.sh
